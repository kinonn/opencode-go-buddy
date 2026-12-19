#pragma once

#include <cstdint>
#include <string>

namespace gobuddy {

struct HttpResponseMeta {
  int status;
  bool chunked;
  bool hasContentLength;
  uint64_t contentLength;

  HttpResponseMeta() : status(0), chunked(false), hasContentLength(false), contentLength(0) {}
};

// Parses "HTTP/1.x NNN[ reason]". Only HTTP/1.0 and HTTP/1.1 are accepted.
bool parseHttpStatusLine(const std::string& line, int& status);

// Applies one "Name: Value" header line. Unknown headers are ignored.
// Malformed Content-Length or conflicting duplicate values return false.
bool applyHttpHeaderLine(const std::string& line, HttpResponseMeta& meta);

// Parses a chunk-size line: hex size with an optional ";ext" suffix.
bool parseChunkSizeLine(const std::string& line, uint64_t& size);

}  // namespace gobuddy
