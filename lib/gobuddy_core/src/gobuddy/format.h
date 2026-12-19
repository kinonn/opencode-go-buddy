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

// Page 2 stat rows: "COST ...  REQ ..." and "TOKENS ...".
std::vector<std::string> statsLines(const MonthStats& stats);

// Page 2: header, left, spent/reset, then statsLines (5 lines total).
std::vector<std::string> budgetLines(const Budget& budget, const MonthStats& stats);

}  // namespace gobuddy
