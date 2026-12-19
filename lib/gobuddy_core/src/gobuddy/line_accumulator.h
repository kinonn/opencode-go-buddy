#pragma once

#include <cstddef>
#include <string>

namespace gobuddy {

// Callback for one complete line (without the trailing LF/CRLF). The pointer
// is only valid for the duration of the callback.
typedef void (*LineCallback)(void* ctx, const char* line, size_t len);

// Splits a byte stream into CRLF/LF-terminated lines with a fixed maximum
// content length. Used by the HTTPS streaming client and testable on the host.
class LineAccumulator {
 public:
  explicit LineAccumulator(size_t maxLine = 512);

  void reset();

  // Feeds bytes. Returns false if a line exceeds maxLine; the failure is sticky.
  bool feed(const char* data, size_t len, LineCallback cb, void* ctx);

  // Emits any trailing unterminated line. Returns false if the accumulator failed.
  bool finish(LineCallback cb, void* ctx);

  bool failed() const;

 private:
  std::string buffer_;
  size_t maxLine_;
  bool failed_;
};

}  // namespace gobuddy
