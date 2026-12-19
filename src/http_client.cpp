#include "http_client.h"

#include <Arduino.h>
#include <WiFiClientSecure.h>

#include <ctime>
#include <string>

#include <gobuddy/http_wire.h>
#include <gobuddy/line_accumulator.h>

#include "certs.h"

namespace {

// One 15 s budget covers TCP connect, TLS handshake, request, headers and body.
constexpr uint32_t kRequestBudgetMs = 15000;
constexpr uint32_t kConnectTimeoutSec = 5;
constexpr uint32_t kHandshakeTimeoutSec = 10;
constexpr size_t kMaxLineLen = 512;
constexpr size_t kMaxHeaderLines = 64;
constexpr time_t kMinValidTime = 1700000000;

bool timeReady() {
  return std::time(nullptr) >= kMinValidTime;
}

bool expired(uint32_t deadline) {
  return static_cast<int32_t>(millis() - deadline) >= 0;
}

bool parseHttpsUrl(const std::string& url, std::string& host, std::string& path) {
  static const char kPrefix[] = "https://";
  const size_t prefixLen = sizeof(kPrefix) - 1;
  if (url.compare(0, prefixLen, kPrefix) != 0) {
    return false;
  }
  const size_t start = prefixLen;
  const size_t slash = url.find('/', start);
  host = url.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
  path = slash == std::string::npos ? std::string("/") : url.substr(slash);
  if (host.empty() || path.empty() || path[0] != '/') {
    return false;
  }
  for (size_t i = 0; i < host.size(); ++i) {
    const char c = host[i];
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                    (c >= '0' && c <= '9') || c == '.' || c == '-';
    if (!ok) {
      return false;
    }
  }
  for (size_t i = 0; i < path.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(path[i]);
    if (c <= 0x20 || c == 0x7f) {
      return false;
    }
  }
  return true;
}

bool safeHeaderValue(const std::string& value) {
  for (size_t i = 0; i < value.size(); ++i) {
    const char c = value[i];
    if (c == '\r' || c == '\n' || c == '\0') {
      return false;
    }
  }
  return true;
}

// Returns 1 for a byte, 0 for EOF, -1 for timeout.
int readByte(WiFiClientSecure& client, uint8_t& out, uint32_t deadline) {
  for (;;) {
    if (client.available() > 0) {
      const int c = client.read();
      if (c < 0) {
        return 0;
      }
      out = static_cast<uint8_t>(c);
      return 1;
    }
    if (!client.connected()) {
      return 0;
    }
    if (expired(deadline)) {
      return -1;
    }
    delay(1);
  }
}

enum class ReadLineResult { Ok, Eof, Timeout, TooLong };

ReadLineResult readLine(WiFiClientSecure& client, std::string& line, uint32_t deadline,
                        size_t maxLen) {
  line.clear();
  for (;;) {
    uint8_t c = 0;
    const int got = readByte(client, c, deadline);
    if (got == 0) {
      return ReadLineResult::Eof;
    }
    if (got < 0) {
      return ReadLineResult::Timeout;
    }
    if (c == '\n') {
      if (!line.empty() && line[line.size() - 1] == '\r') {
        line.resize(line.size() - 1);
      }
      return ReadLineResult::Ok;
    }
    if (line.size() >= maxLen) {
      return ReadLineResult::TooLong;
    }
    line.push_back(static_cast<char>(c));
  }
}

enum class BodyResult { Ok, Eof, Timeout, TooLarge, Error };

template <typename Sink>
BodyResult readExact(WiFiClientSecure& client, uint64_t len, uint32_t deadline, Sink& sink) {
  uint8_t buf[256];
  while (len > 0) {
    if (client.available() > 0) {
      const size_t want = len < sizeof(buf) ? static_cast<size_t>(len) : sizeof(buf);
      const int got = client.read(buf, want);
      if (got <= 0) {
        return BodyResult::Error;
      }
      if (!sink.put(buf, static_cast<size_t>(got))) {
        return BodyResult::TooLarge;
      }
      len -= static_cast<uint64_t>(got);
      continue;
    }
    if (!client.connected()) {
      return BodyResult::Eof;
    }
    if (expired(deadline)) {
      return BodyResult::Timeout;
    }
    delay(1);
  }
  return BodyResult::Ok;
}

template <typename Sink>
BodyResult readToEof(WiFiClientSecure& client, uint32_t deadline, Sink& sink) {
  uint8_t buf[256];
  for (;;) {
    if (client.available() > 0) {
      const int got = client.read(buf, sizeof(buf));
      if (got <= 0) {
        return BodyResult::Error;
      }
      if (!sink.put(buf, static_cast<size_t>(got))) {
        return BodyResult::TooLarge;
      }
      continue;
    }
    if (!client.connected()) {
      return BodyResult::Ok;
    }
    if (expired(deadline)) {
      return BodyResult::Timeout;
    }
    delay(1);
  }
}

template <typename Sink>
BodyResult readChunked(WiFiClientSecure& client, uint32_t deadline, Sink& sink) {
  for (;;) {
    std::string sizeLine;
    const ReadLineResult sizeResult = readLine(client, sizeLine, deadline, 128);
    if (sizeResult == ReadLineResult::Timeout) {
      return BodyResult::Timeout;
    }
    if (sizeResult != ReadLineResult::Ok) {
      return BodyResult::Error;
    }
    uint64_t chunkSize = 0;
    if (!gobuddy::parseChunkSizeLine(sizeLine, chunkSize)) {
      return BodyResult::Error;
    }
    if (chunkSize == 0) {
      return BodyResult::Ok;
    }
    const BodyResult body = readExact(client, chunkSize, deadline, sink);
    if (body != BodyResult::Ok) {
      return body;
    }
    // Chunk data is followed by CRLF (accept a bare LF too).
    uint8_t cr = 0;
    int got = readByte(client, cr, deadline);
    if (got == 0) {
      return BodyResult::Eof;
    }
    if (got < 0) {
      return BodyResult::Timeout;
    }
    if (cr == '\r') {
      uint8_t lf = 0;
      got = readByte(client, lf, deadline);
      if (got == 0) {
        return BodyResult::Eof;
      }
      if (got < 0) {
        return BodyResult::Timeout;
      }
      if (lf != '\n') {
        return BodyResult::Error;
      }
    } else if (cr != '\n') {
      return BodyResult::Error;
    }
  }
}

template <typename Sink>
BodyResult readBody(WiFiClientSecure& client, const gobuddy::HttpResponseMeta& meta,
                    uint32_t deadline, Sink& sink) {
  if (meta.chunked) {
    return readChunked(client, deadline, sink);
  }
  if (meta.hasContentLength) {
    return readExact(client, meta.contentLength, deadline, sink);
  }
  return readToEof(client, deadline, sink);
}

struct JsonSink {
  std::string body;
  size_t limit;
  explicit JsonSink(size_t maxBytes) : limit(maxBytes) {}
  bool put(const uint8_t* data, size_t len) {
    if (len > limit - body.size()) {
      return false;
    }
    body.append(reinterpret_cast<const char*>(data), len);
    return true;
  }
};

struct CsvSink {
  gobuddy::LineAccumulator acc;
  gobuddy::LineCallback cb;
  void* ctx;
  CsvSink(gobuddy::LineCallback callback, void* context) : acc(512), cb(callback), ctx(context) {}
  bool put(const uint8_t* data, size_t len) {
    return acc.feed(reinterpret_cast<const char*>(data), len, cb, ctx);
  }
  bool finish() {
    return acc.finish(cb, ctx);
  }
};

// Opens the TLS connection, sends the request and reads the status line and
// headers under the same deadline. On success, client is positioned at the
// response body and meta is populated.
bool openAndReadHead(WiFiClientSecure& client, const std::string& url, const std::string& bearer,
                     const std::string& orgId, const char* accept, uint32_t& deadline,
                     gobuddy::HttpResponseMeta& meta) {
  std::string host, path;
  if (!parseHttpsUrl(url, host, path) || !safeHeaderValue(bearer) || !safeHeaderValue(orgId)) {
    return false;
  }
  const uint32_t start = millis();
  deadline = start + kRequestBudgetMs;

  client.setCACert(kGtsRootR4Pem);
  client.setTimeout(kConnectTimeoutSec);
  client.setHandshakeTimeout(kHandshakeTimeoutSec);
  if (!client.connect(host.c_str(), 443)) {
    return false;
  }
  if (expired(deadline)) {
    return false;
  }

  std::string request = "GET " + path + " HTTP/1.1\r\nHost: " + host +
                        "\r\nUser-Agent: GoBuddy/1.0\r\nAccept: " + accept +
                        "\r\nAuthorization: Bearer " + bearer + "\r\n";
  if (!orgId.empty()) {
    request += "x-org-id: " + orgId + "\r\n";
  }
  request += "Connection: close\r\n\r\n";
  const size_t sent = client.write(reinterpret_cast<const uint8_t*>(request.data()), request.size());
  if (sent != request.size()) {
    return false;
  }

  std::string line;
  ReadLineResult result = readLine(client, line, deadline, kMaxLineLen);
  if (result != ReadLineResult::Ok) {
    return false;
  }
  int status = 0;
  if (!gobuddy::parseHttpStatusLine(line, status)) {
    return false;
  }
  meta = gobuddy::HttpResponseMeta();
  meta.status = status;

  size_t headerCount = 0;
  for (;;) {
    result = readLine(client, line, deadline, kMaxLineLen);
    if (result != ReadLineResult::Ok) {
      return false;
    }
    if (line.empty()) {
      break;
    }
    if (++headerCount > kMaxHeaderLines || !gobuddy::applyHttpHeaderLine(line, meta)) {
      return false;
    }
  }
  return true;
}

}  // namespace

HttpResult httpsGetJson(const std::string& url, const std::string& bearer,
                        const std::string& orgId, size_t maxBodyBytes) {
  HttpResult result;
  if (!timeReady()) {
    return result;
  }

  WiFiClientSecure client;
  uint32_t deadline = 0;
  gobuddy::HttpResponseMeta meta;
  if (!openAndReadHead(client, url, bearer, orgId, "application/json", deadline, meta)) {
    client.stop();
    return result;
  }
  if (meta.status < 200 || meta.status >= 300) {
    // Error response bodies are never used; skip them so large pages cannot
    // exhaust memory or mask the status code.
    client.stop();
    result.transportOk = true;
    result.status = meta.status;
    return result;
  }
  if (!meta.chunked && meta.hasContentLength && meta.contentLength > maxBodyBytes) {
    client.stop();
    return result;
  }

  JsonSink sink(maxBodyBytes);
  const BodyResult body = readBody(client, meta, deadline, sink);
  client.stop();
  if (body != BodyResult::Ok) {
    return result;
  }
  result.transportOk = true;
  result.status = meta.status;
  result.body.swap(sink.body);
  return result;
}

int httpsGetLines(const std::string& url, const std::string& bearer, LineCallback cb, void* ctx) {
  if (!timeReady()) {
    return -1;
  }

  WiFiClientSecure client;
  uint32_t deadline = 0;
  gobuddy::HttpResponseMeta meta;
  if (!openAndReadHead(client, url, bearer, "", "text/csv", deadline, meta)) {
    client.stop();
    return -1;
  }
  if (meta.status != 200) {
    client.stop();
    return meta.status;
  }

  CsvSink sink(cb, ctx);
  const BodyResult body = readBody(client, meta, deadline, sink);
  client.stop();
  if (body != BodyResult::Ok || !sink.finish()) {
    return -1;
  }
  return meta.status;
}
