#pragma once

#include <string>

#include <gobuddy/model.h>

namespace gobuddy {

enum class ParseStatus { Ok, Unavailable, Invalid };

// Parses the Go usage payload. Requires rolling/weekly/monthly with numeric
// percent and ISO resetsAt. "rate-limited" forces percent=100 and limited=true;
// any other status leaves limited=false and clamps percent to 0..100.
bool parseGoUsageJson(const char* json, GoUsage& out);

struct IdentityInfo {
  bool personalKey;
  std::string userId;
  std::string workspaceId;

  IdentityInfo() : personalKey(false) {}
};

// Parses /api/v2/me. Returns false on malformed JSON or missing credential.kind.
// A non-personal key is valid output with personalKey=false.
bool parseIdentityJson(const char* json, IdentityInfo& out);

// Parses /api/policies/current-budgets. Empty array => Unavailable; unparseable
// or no valid entries => Invalid; otherwise picks lowest remaining all-spend
// entry, falling back to lowest remaining entry.
ParseStatus parseCurrentBudgetsJson(const char* json, Budget& out);

// Parses the internal Console usage summary for a period. Requires
// totalRequests and totalCostMicroCents; token fields are optional and summed.
// Numbers may be JSON numbers or unsigned decimal strings. Invalid input
// leaves out untouched.
ParseStatus parseUsageSummaryJson(const char* json, MonthStats& out);

// Parses /api/v2/budgets/members and selects userId's entry. Null/absent limit
// or missing user => Unavailable; malformed matching entry/JSON => Invalid.
ParseStatus parseMemberBudgetsJson(const char* json, const std::string& userId, Budget& out);

}  // namespace gobuddy
