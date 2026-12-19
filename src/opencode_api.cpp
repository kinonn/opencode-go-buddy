#include "opencode_api.h"

#include <cstdio>

#include <gobuddy/csv_month.h>
#include <gobuddy/json_parse.h>

#include "http_client.h"

namespace {

const char* const kGoUsageUrl = "https://opencode.ai/inference/go/v1/usage";
const char* const kMeUrl = "https://opencode.ai/console/api/v2/me";
const char* const kUsageExportUrl = "https://opencode.ai/console/api/v2/usage/export";
const char* const kCurrentBudgetsUrl = "https://opencode.ai/console/api/policies/current-budgets";
const char* const kMemberBudgetsUrl = "https://opencode.ai/console/api/v2/budgets/members";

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

struct StatsStream {
  gobuddy::CsvMonthAggregator agg;
  bool beginOk;

  StatsStream(const std::string& monthStart, const std::string& userId)
      : agg(), beginOk(agg.begin(monthStart, userId)) {}
};

void statsLineCallback(void* ctx, const char* line, size_t len) {
  StatsStream* stream = static_cast<StatsStream*>(ctx);
  if (stream->beginOk) {
    stream->agg.addLine(std::string(line, len));
  }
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

ApiResult fetchMonthStats(const AppConfig& cfg, const std::string& userId,
                          const std::string& monthStart, gobuddy::MonthStats& out) {
  const std::string url =
      std::string(kUsageExportUrl) + "?range=90d&user_id=" + urlEncode(userId);
  StatsStream stream(monthStart, userId);
  const int status = httpsGetLines(url, cfg.consoleKey, statsLineCallback, &stream);
  if (status < 0) {
    return ApiResult(ApiStatus::Transient, 0);
  }
  if (status != 200) {
    return ApiResult(classifyHttp(status), status);
  }
  if (!stream.agg.headerOk()) {
    return ApiResult(ApiStatus::Transient, status);
  }
  out = stream.agg.stats();
  return ApiResult(ApiStatus::Ok, status);
}

ApiResult fetchBudget(const AppConfig& cfg, const std::string& workspaceId,
                      const std::string& userId, gobuddy::Budget& out) {
  // Source (a): internal endpoint used by OpenCode's own Usage dialog.
  const HttpResult internal = httpsGetJson(kCurrentBudgetsUrl, cfg.consoleKey, workspaceId, kJsonCap);
  if (!internal.transportOk) {
    return ApiResult(ApiStatus::Transient, 0);
  }
  if (internal.status == 401) {
    return ApiResult(ApiStatus::Auth, internal.status);
  }
  if (internal.status == 200) {
    gobuddy::Budget candidate;
    const gobuddy::ParseStatus parsed = gobuddy::parseCurrentBudgetsJson(internal.body.c_str(), candidate);
    if (parsed == gobuddy::ParseStatus::Ok) {
      out = candidate;
      return ApiResult(ApiStatus::Ok, internal.status);
    }
    if (parsed == gobuddy::ParseStatus::Invalid) {
      return ApiResult(ApiStatus::Transient, internal.status);
    }
    // Unavailable (empty budgets array) -> try the public fallback.
  } else if (internal.status != 403 && internal.status != 404) {
    return ApiResult(classifyHttp(internal.status), internal.status);
  }

  // Source (b): public spec, deprecated member budgets endpoint.
  const HttpResult member = httpsGetJson(kMemberBudgetsUrl, cfg.consoleKey, "", kJsonCap);
  if (!member.transportOk) {
    return ApiResult(ApiStatus::Transient, 0);
  }
  if (member.status == 401) {
    return ApiResult(ApiStatus::Auth, member.status);
  }
  if (member.status == 403 || member.status == 404) {
    return ApiResult(ApiStatus::Unavailable, member.status);
  }
  if (member.status != 200) {
    return ApiResult(classifyHttp(member.status), member.status);
  }
  gobuddy::Budget candidate;
  const gobuddy::ParseStatus parsed =
      gobuddy::parseMemberBudgetsJson(member.body.c_str(), userId, candidate);
  if (parsed == gobuddy::ParseStatus::Ok) {
    out = candidate;
    return ApiResult(ApiStatus::Ok, member.status);
  }
  if (parsed == gobuddy::ParseStatus::Unavailable) {
    return ApiResult(ApiStatus::Unavailable, member.status);
  }
  return ApiResult(ApiStatus::Transient, member.status);
}
