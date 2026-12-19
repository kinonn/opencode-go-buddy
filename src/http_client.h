#pragma once

#include <cstddef>
#include <string>

struct HttpResult {
  bool transportOk;
  int status;
  std::string body;

  HttpResult() : transportOk(false), status(0) {}
  HttpResult(bool ok, int code, const std::string& text) : transportOk(ok), status(code), body(text) {}
};

// Verified HTTPS GET returning a JSON body. Returns transportOk=false
// before connecting if time is not synced or on transport/TLS/timeout/oversize
// failure. Non-2xx responses return transportOk=true with the HTTP status and
// an empty body (error bodies are never read). The whole exchange (connect,
// handshake, request, headers, body) runs under one 15-second deadline.
HttpResult httpsGetJson(const std::string& url, const std::string& bearer,
                        const std::string& orgId = "", size_t maxBodyBytes = 32768);
