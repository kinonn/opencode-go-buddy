#pragma once

#include <vector>

#include <gobuddy/model.h>

namespace gobuddy {

enum class SourceState { Ok, Stale, Auth };

struct SourceStatus {
  SourceState state;
  int code;

  SourceStatus() : state(SourceState::Stale), code(0) {}
  SourceStatus(SourceState s, int c) : state(s), code(c) {}
};

struct StatusUpdate {
  SourceStatus go;
  SourceStatus stats;
  SourceStatus keys;
};

// Parsed subset of the backend's retained state JSON. Sections absent from the
// message leave their has* flag false so cached values stay on screen.
struct StateUpdate {
  bool hasGo;
  GoUsage go;
  bool hasBilling;
  BillingPeriod period;
  UsageStats stats;
  bool hasKeys;
  std::vector<ApiKeyUsage> keys;

  StateUpdate() : hasGo(false), go(), hasBilling(false), period(), stats(), hasKeys(false), keys() {}
};

// Parses the backend <base>/state JSON. Present sections must be well formed;
// unknown fields are ignored. On failure out is left untouched.
bool parseStateJson(const char* json, StateUpdate& out);

// Parses the backend <base>/status JSON. Requires go, stats and keys objects
// with state "ok", "stale" or "auth" and a non-negative HTTP code.
bool parseStatusJson(const char* json, StatusUpdate& out);

}  // namespace gobuddy
