#include "http_client.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

#include <ctime>

#include "certs.h"

namespace {

constexpr uint32_t kTimeoutMs = 15000;
constexpr time_t kMinValidTime = 1700000000;

bool timeReady() {
  return std::time(nullptr) >= kMinValidTime;
}

class LineSink : public Stream {
 public:
  LineSink(LineCallback cb, void* ctx) : acc_(512), cb_(cb), ctx_(ctx), sinkFailed_(false) {}

  size_t write(uint8_t b) override {
    return write(&b, 1);
  }

  size_t write(const uint8_t* buffer, size_t size) override {
    if (buffer == nullptr || size == 0) {
      return 0;
    }
    if (!sinkFailed_) {
      if (!acc_.feed(reinterpret_cast<const char*>(buffer), size, cb_, ctx_)) {
        sinkFailed_ = true;
      }
    }
    return size;
  }

  int available() override {
    return 0;
  }

  int read() override {
    return -1;
  }

  int peek() override {
    return -1;
  }

  void flush() override {}

  bool finish() {
    if (!acc_.finish(cb_, ctx_)) {
      sinkFailed_ = true;
    }
    return !sinkFailed_;
  }

  bool failed() const {
    return sinkFailed_;
  }

 private:
  gobuddy::LineAccumulator acc_;
  LineCallback cb_;
  void* ctx_;
  bool sinkFailed_;
};

void addRequestHeaders(HTTPClient& http, const std::string& bearer, const char* accept,
                       const std::string& orgId) {
  http.addHeader("Authorization", String("Bearer ") + bearer.c_str());
  http.addHeader("Accept", accept);
  if (!orgId.empty()) {
    http.addHeader("x-org-id", orgId.c_str());
  }
}

}  // namespace

HttpResult httpsGetJson(const std::string& url, const std::string& bearer,
                        const std::string& orgId, size_t maxBodyBytes) {
  HttpResult result;
  if (!timeReady()) {
    return result;
  }

  WiFiClientSecure client;
  client.setCACert(kGtsRootR4Pem);

  HTTPClient http;
  http.setTimeout(kTimeoutMs);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  if (!http.begin(client, String(url.c_str()))) {
    return result;
  }
  addRequestHeaders(http, bearer, "application/json", orgId);

  const int code = http.GET();
  if (code <= 0) {
    http.end();
    return result;
  }
  const int declaredSize = http.getSize();
  if (declaredSize > 0 && static_cast<size_t>(declaredSize) > maxBodyBytes) {
    http.end();
    return result;
  }
  const String body = http.getString();
  http.end();
  if (body.length() > maxBodyBytes) {
    return result;
  }
  result.transportOk = true;
  result.status = code;
  result.body.assign(body.c_str(), body.length());
  return result;
}

int httpsGetLines(const std::string& url, const std::string& bearer, LineCallback cb, void* ctx) {
  if (!timeReady()) {
    return -1;
  }

  WiFiClientSecure client;
  client.setCACert(kGtsRootR4Pem);

  HTTPClient http;
  http.setTimeout(kTimeoutMs);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  if (!http.begin(client, String(url.c_str()))) {
    return -1;
  }
  addRequestHeaders(http, bearer, "text/csv", "");

  const int code = http.GET();
  if (code <= 0) {
    http.end();
    return -1;
  }
  if (code != 200) {
    http.end();
    return code;
  }

  LineSink sink(cb, ctx);
  const int written = http.writeToStream(&sink);
  http.end();
  if (written < 0 || sink.failed()) {
    return -1;
  }
  if (!sink.finish()) {
    return -1;
  }
  return code;
}
