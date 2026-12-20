#pragma once

#include <string>

#include <gobuddy/model.h>

#include "app_config.h"

enum class ApiStatus { Ok, Auth, Unavailable, Transient };

struct ApiResult {
  ApiStatus status;
  int code;

  ApiResult() : status(ApiStatus::Transient), code(0) {}
  ApiResult(ApiStatus s, int c) : status(s), code(c) {}
};

ApiResult fetchGoUsage(const AppConfig& cfg, gobuddy::GoUsage& out);
ApiResult fetchIdentity(const AppConfig& cfg, std::string& userId, std::string& workspaceId);
ApiResult fetchPeriodStats(const AppConfig& cfg, const std::string& workspaceId,
                           const std::string& userId, const std::string& fromDate,
                           const std::string& toDate, gobuddy::UsageStats& out);
ApiResult fetchApiKeyUsage(const AppConfig& cfg, const std::string& workspaceId,
                           const std::string& fromDate, const std::string& toDate,
                           std::vector<gobuddy::ApiKeyUsage>& out);
