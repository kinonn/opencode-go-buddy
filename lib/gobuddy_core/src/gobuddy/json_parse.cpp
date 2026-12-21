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

bool parseMeterState(JsonVariantConst value, GoMeter& out) {
  if (!value.is<JsonObjectConst>()) {
    return false;
  }
  double percent = 0.0;
  int64_t resetsAt = 0;
  if (!readNumber(value["percent"], percent) || !readIso(value["resets_at"], resetsAt)) {
    return false;
  }
  int shown = 0;
  if (percent >= 100.0) {
    shown = 100;
  } else if (percent > 0.0) {
    shown = static_cast<int>(percent);
  }
  out = GoMeter(shown, false, resetsAt);
  return true;
}

bool parseSourceStatus(JsonVariantConst value, SourceStatus& out) {
  if (!value.is<JsonObjectConst>()) {
    return false;
  }
  std::string state;
  if (!readString(value["state"], state)) {
    return false;
  }
  SourceState parsed;
  if (state == "ok") {
    parsed = SourceState::Ok;
  } else if (state == "stale") {
    parsed = SourceState::Stale;
  } else if (state == "auth") {
    parsed = SourceState::Auth;
  } else {
    return false;
  }
  JsonVariantConst codeValue = value["code"];
  if (!codeValue.is<int>()) {
    return false;
  }
  const int code = codeValue.as<int>();
  if (code < 0) {
    return false;
  }
  out = SourceStatus(parsed, code);
  return true;
}

}  // namespace

bool parseStateJson(const char* json, StateUpdate& out) {
  if (json == nullptr) {
    return false;
  }
  JsonDocument doc;
  if (deserializeJson(doc, json)) {
    return false;
  }
  JsonObjectConst root = doc.as<JsonObjectConst>();
  if (root.isNull()) {
    return false;
  }

  StateUpdate parsed;
  if (!root["go"].isNull()) {
    GoMeter rolling, weekly, monthly;
    if (!parseMeterState(root["go"]["rolling"], rolling) ||
        !parseMeterState(root["go"]["weekly"], weekly) ||
        !parseMeterState(root["go"]["monthly"], monthly)) {
      return false;
    }
    parsed.hasGo = true;
    parsed.go.rolling = rolling;
    parsed.go.weekly = weekly;
    parsed.go.monthly = monthly;
  }

  if (!root["billing"].isNull()) {
    JsonObjectConst billing = root["billing"].as<JsonObjectConst>();
    if (billing.isNull()) {
      return false;
    }
    int64_t periodStart = 0, periodReset = 0;
    uint64_t cost = 0, requests = 0, tokens = 0;
    if (!readIso(billing["period_start"], periodStart) ||
        !readIso(billing["period_reset"], periodReset) ||
        !readUint(billing["cost_micro_cents"], cost) ||
        !readUint(billing["requests"], requests) ||
        !readUint(billing["tokens"], tokens)) {
      return false;
    }
    parsed.hasBilling = true;
    parsed.period = BillingPeriod(periodStart, periodReset);
    parsed.stats = UsageStats(cost, requests, tokens);
  }

  if (!root["api_keys"].isNull()) {
    if (!root["api_keys"].is<JsonArrayConst>()) {
      return false;
    }
    std::vector<ApiKeyUsage> keys;
    for (JsonVariantConst itemVar : root["api_keys"].as<JsonArrayConst>()) {
      JsonObjectConst item = itemVar.as<JsonObjectConst>();
      if (item.isNull()) {
        return false;
      }
      std::string name;
      uint64_t cost = 0;
      uint64_t tokens = 0;
      if (!readString(item["name"], name) || !readUint(item["cost_micro_cents"], cost)) {
        return false;
      }
      if (!item["tokens"].isNull() && !readUint(item["tokens"], tokens)) {
        return false;
      }
      keys.push_back(ApiKeyUsage(name, cost, tokens));
    }
    parsed.hasKeys = true;
    parsed.keys.swap(keys);
  }

  out = parsed;
  return true;
}

bool parseStatusJson(const char* json, StatusUpdate& out) {
  if (json == nullptr) {
    return false;
  }
  JsonDocument doc;
  if (deserializeJson(doc, json)) {
    return false;
  }
  JsonObjectConst root = doc.as<JsonObjectConst>();
  if (root.isNull()) {
    return false;
  }
  StatusUpdate parsed;
  if (!parseSourceStatus(root["go"], parsed.go) ||
      !parseSourceStatus(root["stats"], parsed.stats) ||
      !parseSourceStatus(root["keys"], parsed.keys)) {
    return false;
  }
  out = parsed;
  return true;
}

}  // namespace gobuddy
