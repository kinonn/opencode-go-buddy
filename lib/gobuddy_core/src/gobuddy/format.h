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

// Page 1: three meter rows (21 columns each).
std::vector<std::string> goLines(const GoUsage& usage, int64_t nowEpoch);

// Page 2: period date range, "COST ...", "REQUESTS ..." (exact), "TOKENS ..."
// (4 lines total; exact requests fall back to compact only past 12 digits).
std::vector<std::string> billingLines(const BillingPeriod& period, const UsageStats& stats);

// Page 3: number of pages needed for positive-cost keys, minimum 1.
size_t apiKeyPageCount(const std::vector<ApiKeyUsage>& keys);

// Page 3: up to 5 rows per page "<name> <share>% <cost>" sorted by cost
// descending. Names are up to 10 chars and cost fits 6 chars (up to $99.99,
// then whole dollars/compact). Shares use the total cost across all keys.
// Out-of-range page is clamped to the last page. No positive usage returns
// one "NO API KEY USAGE" line.
std::vector<std::string> apiKeyShareLines(const std::vector<ApiKeyUsage>& keys, size_t page);

// Page 4: number of pages needed for positive-token keys, minimum 1.
size_t apiKeyTokenPageCount(const std::vector<ApiKeyUsage>& keys);

// Page 4: up to 5 rows per page "<name> <share>% <tokens>" sorted by tokens
// descending, using one-decimal compact token counts in the same 6-char value
// field. Shares use the total tokens across all positive-token keys; zero-token
// keys are omitted; out-of-range page clamps to the last page; no usage returns
// "NO API KEY USAGE".
std::vector<std::string> apiKeyTokenShareLines(const std::vector<ApiKeyUsage>& keys, size_t page);

}  // namespace gobuddy
