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
// before connecting if time is not synced; non-2xx responses return
// transportOk=true with the HTTP status and body.
HttpResult httpsGetJson(const std::string& url, const std::string& bearer,
                        const std::string& orgId = "", size_t maxBodyBytes = 32768);

// Verified HTTPS GET streaming each response line to cb. Returns the HTTP
// status (>0) when the response completed, or <0 on transport/TLS/timeout/
// line-length failure. Non-200 responses are returned without streaming.
int httpsGetLines(const std::string& url, const std::string& bearer, LineCallback cb, void* ctx);
