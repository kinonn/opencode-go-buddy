#include <gobuddy/http_wire.h>

#include <limits>

namespace gobuddy {
namespace {

std::string trimOws(const std::string& text) {
  size_t begin = 0;
  while (begin < text.size() && (text[begin] == ' ' || text[begin] == '\t' || text[begin] == '\r')) {
    ++begin;
  }
  size_t end = text.size();
  while (end > begin &&
         (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r')) {
    --end;
  }
  return text.substr(begin, end - begin);
}

std::string lowerAscii(const std::string& text) {
  std::string out = text;
  for (size_t i = 0; i < out.size(); ++i) {
    if (out[i] >= 'A' && out[i] <= 'Z') {
      out[i] = static_cast<char>(out[i] - 'A' + 'a');
    }
  }
  return out;
}

bool parseDecimal(const std::string& text, uint64_t& out) {
  if (text.empty()) {
    return false;
  }
  uint64_t value = 0;
  const uint64_t maxU64 = std::numeric_limits<uint64_t>::max();
  for (size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    if (c < '0' || c > '9') {
      return false;
    }
    const uint64_t digit = static_cast<uint64_t>(c - '0');
    if (value > (maxU64 - digit) / 10ULL) {
      return false;
    }
    value = value * 10ULL + digit;
  }
  out = value;
  return true;
}

int hexValue(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  if (c >= 'A' && c <= 'F') {
    return c - 'A' + 10;
  }
  return -1;
}

}  // namespace

bool parseHttpStatusLine(const std::string& line, int& status) {
  // "HTTP/1.1 200" minimum length is 12.
  if (line.size() < 12 || line.compare(0, 7, "HTTP/1.") != 0) {
    return false;
  }
  if (line[7] != '0' && line[7] != '1') {
    return false;
  }
  if (line[8] != ' ') {
    return false;
  }
  if (line[12] != '\0' && line[12] != ' ') {
    return false;
  }
  int code = 0;
  for (size_t i = 9; i < 12; ++i) {
    if (line[i] < '0' || line[i] > '9') {
      return false;
    }
    code = code * 10 + (line[i] - '0');
  }
  if (code < 100 || code > 599) {
    return false;
  }
  status = code;
  return true;
}

bool applyHttpHeaderLine(const std::string& line, HttpResponseMeta& meta) {
  const size_t colon = line.find(':');
  if (colon == std::string::npos) {
    return false;
  }
  const std::string name = lowerAscii(trimOws(line.substr(0, colon)));
  if (name.empty()) {
    return false;
  }
  const std::string value = trimOws(line.substr(colon + 1));
  if (name == "content-length") {
    uint64_t length = 0;
    if (!parseDecimal(value, length)) {
      return false;
    }
    if (meta.hasContentLength && meta.contentLength != length) {
      return false;
    }
    meta.hasContentLength = true;
    meta.contentLength = length;
    return true;
  }
  if (name == "transfer-encoding") {
    if (lowerAscii(value).find("chunked") != std::string::npos) {
      meta.chunked = true;
    }
    return true;
  }
  return true;
}

bool parseChunkSizeLine(const std::string& line, uint64_t& size) {
  std::string text = trimOws(line);
  const size_t semi = text.find(';');
  if (semi != std::string::npos) {
    text = trimOws(text.substr(0, semi));
  }
  if (text.empty()) {
    return false;
  }
  uint64_t value = 0;
  for (size_t i = 0; i < text.size(); ++i) {
    const int digit = hexValue(text[i]);
    if (digit < 0) {
      return false;
    }
    if (value > (std::numeric_limits<uint64_t>::max() - static_cast<uint64_t>(digit)) / 16ULL) {
      return false;
    }
    value = value * 16ULL + static_cast<uint64_t>(digit);
  }
  size = value;
  return true;
}

}  // namespace gobuddy
