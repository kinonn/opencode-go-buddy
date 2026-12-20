#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <gobuddy/model.h>

namespace gobuddy {

std::string formatCountdown(int64_t remainingSec);
std::string formatPercent(int percent);
std::string formatMoney(uint64_t microCents);
std::string formatCompact(uint64_t value);

// Page 1: header + three meter rows (21 columns each).
std::vector<std::string> goLines(const GoUsage& usage, int64_t nowEpoch);

// Page 2: period date range, "COST ...", "REQUESTS ..." (exact), "TOKENS ..."
// (4 lines total; exact requests fall back to compact only past 12 digits).
std::vector<std::string> billingLines(const BillingPeriod& period, const UsageStats& stats);

}  // namespace gobuddy
