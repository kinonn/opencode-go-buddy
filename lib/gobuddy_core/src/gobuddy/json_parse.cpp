#include <gobuddy/json_parse.h>

#include <ArduinoJson.h>
#include <gobuddy/time_util.h>

#include <cmath>
#include <cstdint>
#include <limits>

namespace gobuddy {
namespace {

bool readString(JsonVariantConst value, std::string& out) {
  if (!value.is<const char*>()) {
    return false;
  }
  const char* text = value.as<const char*>();
  if (text == nullptr) {
    return false;
  }
  out.assign(text);
  return true;
}

bool readNumber(JsonVariantConst value, double& out) {
  if (value.isNull() || !value.is<double>()) {
    return false;
  }
  const double number = value.as<double>();
  if (!std::isfinite(number)) {
    return false;
  }
  out = number;
  return true;
}

bool readIso(JsonVariantConst value, int64_t& out) {
  if (!value.is<const char*>()) {
    return false;
  }
  const char* text = value.as<const char*>();
  return text != nullptr && parseIso8601Utc(text, out);
}

bool parseUintString(const char* text, uint64_t& out) {
  if (text == nullptr || *text == '\0') {
    return false;
  }
  uint64_t value = 0;
  for (const char* p = text; *p != '\0'; ++p) {
    if (*p < '0' || *p > '9') {
      return false;
    }
    const uint64_t digit = static_cast<uint64_t>(*p - '0');
    if (value > (std::numeric_limits<uint64_t>::max() - digit) / 10ULL) {
      return false;
    }
    value = value * 10ULL + digit;
  }
  out = value;
  return true;
}

bool readUint(JsonVariantConst value, uint64_t& out) {
  if (value.isNull()) {
    return false;
  }
  if (value.is<uint64_t>()) {
    out = value.as<uint64_t>();
    return true;
  }
  if (value.is<const char*>()) {
    return parseUintString(value.as<const char*>(), out);
  }
  return false;
}

bool parseMeter(JsonVariantConst value, GoMeter& out) {
  JsonObjectConst meter = value.as<JsonObjectConst>();
  if (meter.isNull()) {
    return false;
  }
  double percent = 0.0;
  int64_t resetsAt = 0;
  if (!readNumber(meter["percent"], percent) || !readIso(meter["resetsAt"], resetsAt)) {
    return false;
  }
  bool limited = false;
  if (!meter["status"].isNull()) {
    std::string status;
    if (!readString(meter["status"], status)) {
      return false;
    }
    limited = status == "rate-limited";
  }
  int shown = 100;
  if (!limited) {
    if (percent <= 0.0) {
      shown = 0;
    } else if (percent >= 100.0) {
      shown = 100;
    } else {
      shown = static_cast<int>(percent);
    }
  }
  out = GoMeter(shown, limited, resetsAt);
  return true;
}

}  // namespace

bool parseGoUsageJson(const char* json, GoUsage& out) {
  if (json == nullptr) {
    return false;
  }
  JsonDocument doc;
  JsonDocument filter;
  const char* meters[3] = {"rolling", "weekly", "monthly"};
  for (int i = 0; i < 3; ++i) {
    filter["usage"][meters[i]]["status"] = true;
    filter["usage"][meters[i]]["percent"] = true;
    filter["usage"][meters[i]]["resetsAt"] = true;
  }
  if (deserializeJson(doc, json, DeserializationOption::Filter(filter))) {
    return false;
  }
  JsonObjectConst usage = doc["usage"].as<JsonObjectConst>();
  if (usage.isNull()) {
    return false;
  }
  GoMeter rolling, weekly, monthly;
  if (!parseMeter(usage["rolling"], rolling) || !parseMeter(usage["weekly"], weekly) ||
      !parseMeter(usage["monthly"], monthly)) {
    return false;
  }
  out.rolling = rolling;
  out.weekly = weekly;
  out.monthly = monthly;
  return true;
}

bool parseIdentityJson(const char* json, IdentityInfo& out) {
  if (json == nullptr) {
    return false;
  }
  JsonDocument doc;
  JsonDocument filter;
  filter["workspace"]["id"] = true;
  filter["credential"]["kind"] = true;
  filter["credential"]["user"]["id"] = true;
  if (deserializeJson(doc, json, DeserializationOption::Filter(filter))) {
    return false;
  }
  JsonObjectConst root = doc.as<JsonObjectConst>();
  if (root.isNull()) {
    return false;
  }
  std::string kind;
  if (!readString(root["credential"]["kind"], kind)) {
    return false;
  }
  IdentityInfo info;
  info.personalKey = kind == "personal_key";
  if (info.personalKey) {
    if (!readString(root["credential"]["user"]["id"], info.userId) || info.userId.empty() ||
        !readString(root["workspace"]["id"], info.workspaceId) || info.workspaceId.empty()) {
      return false;
    }
  } else {
    readString(root["workspace"]["id"], info.workspaceId);
  }
  out = info;
  return true;
}

ParseStatus parseUsageSummaryJson(const char* json, UsageStats& out) {
  if (json == nullptr) {
    return ParseStatus::Invalid;
  }
  static const char* const kTokenFields[] = {
      "totalInputTokens",        "totalOutputTokens",      "totalCacheReadTokens",
      "totalCacheWrite5mTokens", "totalCacheWrite1hTokens"};
  JsonDocument doc;
  JsonDocument filter;
  filter["totalRequests"] = true;
  filter["totalCostMicroCents"] = true;
  for (size_t i = 0; i < sizeof(kTokenFields) / sizeof(kTokenFields[0]); ++i) {
    filter[kTokenFields[i]] = true;
  }
  if (deserializeJson(doc, json, DeserializationOption::Filter(filter))) {
    return ParseStatus::Invalid;
  }
  JsonObjectConst root = doc.as<JsonObjectConst>();
  if (root.isNull()) {
    return ParseStatus::Invalid;
  }
  uint64_t requests = 0;
  uint64_t cost = 0;
  if (!readUint(root["totalRequests"], requests) ||
      !readUint(root["totalCostMicroCents"], cost)) {
    return ParseStatus::Invalid;
  }
  const uint64_t maxU64 = std::numeric_limits<uint64_t>::max();
  uint64_t tokens = 0;
  for (size_t i = 0; i < sizeof(kTokenFields) / sizeof(kTokenFields[0]); ++i) {
    JsonVariantConst value = root[kTokenFields[i]];
    if (value.isNull()) {
      continue;
    }
    uint64_t part = 0;
    if (!readUint(value, part) || tokens > maxU64 - part) {
      return ParseStatus::Invalid;
    }
    tokens += part;
  }
  out = UsageStats(cost, requests, tokens);
  return ParseStatus::Ok;
}

}  // namespace gobuddy
