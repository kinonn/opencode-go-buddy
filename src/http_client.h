#pragma once

#include <cstddef>
#include <string>

#include <gobuddy/line_accumulator.h>

struct HttpResult {
  bool transportOk;
  int status;
  std::string body;

  HttpResult() : transportOk(false), status(0) {}
  HttpResult(bool ok, int code, const std::string& text) : transportOk(ok), status(code), body(text) {}
};

// Callback for one complete line of a text/csv response (LF/CRLF removed).
using LineCallback = gobuddy::LineCallback;

// Verified HTTPS GET returning a small JSON body. Returns transportOk=false
// before connecting if time is not synced or on transport/TLS/timeout/oversize
// failure. Non-2xx responses return transportOk=true with the HTTP status and
// an empty body (error bodies are never read). The whole exchange (connect,
// handshake, request, headers, body) runs under one 15-second deadline.
HttpResult httpsGetJson(const std::string& url, const std::string& bearer,
                        const std::string& orgId = "", size_t maxBodyBytes = 32768);

// Verified HTTPS GET streaming each 200-response line to cb under the same
// 15-second deadline. Returns 200 when the body completed, another positive
// HTTP status for non-200 responses (body not streamed), or <0 on transport/
// TLS/timeout/line-length failure.
int httpsGetLines(const std::string& url, const std::string& bearer, LineCallback cb, void* ctx);
