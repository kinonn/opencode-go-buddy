#include "opencode_api.h"

#include <cstdio>

#include <gobuddy/json_parse.h>

#include "http_client.h"

namespace {

const char* const kGoUsageUrl = "https://opencode.ai/inference/go/v1/usage";
const char* const kMeUrl = "https://opencode.ai/console/api/v2/me";
const char* const kUsageSummaryUrl = "https://opencode.ai/console/api/usage/summary";
const char* const kUsageKeysUrl = "https://opencode.ai/console/api/usage/keys";

constexpr size_t kJsonCap = 32768;

std::string urlEncode(const std::string& text) {
  std::string out;
  out.reserve(text.size() * 3);
  for (size_t i = 0; i < text.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    const bool unreserved = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                            (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_' || c == '~';
    if (unreserved) {
      out.push_back(static_cast<char>(c));
    } else {
      char buf[4];
      std::snprintf(buf, sizeof buf, "%%%02X", static_cast<unsigned>(c));
      out += buf;
    }
  }
  return out;
}

ApiStatus classifyHttp(int status) {
  return (status == 401 || status == 403) ? ApiStatus::Auth : ApiStatus::Transient;
}

}  // namespace

ApiResult fetchGoUsage(const AppConfig& cfg, gobuddy::GoUsage& out) {
  const HttpResult http = httpsGetJson(kGoUsageUrl, cfg.goKey, "", 16384);
  if (!http.transportOk) {
    return ApiResult(ApiStatus::Transient, 0);
  }
  if (http.status != 200) {
    return ApiResult(classifyHttp(http.status), http.status);
  }
  if (!gobuddy::parseGoUsageJson(http.body.c_str(), out)) {
    return ApiResult(ApiStatus::Transient, http.status);
  }
  return ApiResult(ApiStatus::Ok, http.status);
}

ApiResult fetchIdentity(const AppConfig& cfg, std::string& userId, std::string& workspaceId) {
  const HttpResult http = httpsGetJson(kMeUrl, cfg.consoleKey, "", 16384);
  if (!http.transportOk) {
    return ApiResult(ApiStatus::Transient, 0);
  }
  if (http.status != 200) {
    return ApiResult(classifyHttp(http.status), http.status);
  }
  gobuddy::IdentityInfo info;
  if (!gobuddy::parseIdentityJson(http.body.c_str(), info)) {
    return ApiResult(ApiStatus::Transient, http.status);
  }
  if (!info.personalKey) {
    return ApiResult(ApiStatus::Auth, 0);
  }
  userId = info.userId;
  workspaceId = info.workspaceId;
  return ApiResult(ApiStatus::Ok, http.status);
}

ApiResult fetchPeriodStats(const AppConfig& cfg, const std::string& workspaceId,
                           const std::string& userId, const std::string& fromDate,
                           const std::string& toDate, gobuddy::UsageStats& out) {
  // Same summary query Console sends for its "This period" range, including
  // legacy keys so Go-subscriber usage is not dropped.
  const std::string url = std::string(kUsageSummaryUrl) + "?range=30d&from=" +
                          urlEncode(fromDate) + "&to=" + urlEncode(toDate) +
                          "&userId=" + urlEncode(userId) + "&includeLegacyKeys=true";
  const HttpResult http = httpsGetJson(url, cfg.consoleKey, workspaceId, kJsonCap);
  if (!http.transportOk) {
    return ApiResult(ApiStatus::Transient, 0);
  }
  if (http.status != 200) {
    return ApiResult(classifyHttp(http.status), http.status);
  }
  gobuddy::UsageStats fresh;
  if (gobuddy::parseUsageSummaryJson(http.body.c_str(), fresh) != gobuddy::ParseStatus::Ok) {
    return ApiResult(ApiStatus::Transient, http.status);
  }
  out = fresh;
  return ApiResult(ApiStatus::Ok, http.status);
}

ApiResult fetchApiKeyUsage(const AppConfig& cfg, const std::string& workspaceId,
                           const std::string& fromDate, const std::string& toDate,
                           std::vector<gobuddy::ApiKeyUsage>& out) {
  // Same query as Console's usage page with view=keys for one period.
  const std::string url = std::string(kUsageKeysUrl) + "?range=30d&from=" +
                          urlEncode(fromDate) + "&to=" + urlEncode(toDate);
  const HttpResult http = httpsGetJson(url, cfg.consoleKey, workspaceId, kJsonCap);
  if (!http.transportOk) {
    return ApiResult(ApiStatus::Transient, 0);
  }
  if (http.status != 200) {
    return ApiResult(classifyHttp(http.status), http.status);
  }
  std::vector<gobuddy::ApiKeyUsage> fresh;
  if (gobuddy::parseApiKeyUsageJson(http.body.c_str(), fresh) != gobuddy::ParseStatus::Ok) {
    return ApiResult(ApiStatus::Transient, http.status);
  }
  out.swap(fresh);
  return ApiResult(ApiStatus::Ok, http.status);
}
