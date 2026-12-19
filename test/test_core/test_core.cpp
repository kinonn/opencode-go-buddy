// test/test_core/test_core.cpp
#include <unity.h>
#include <gobuddy/format.h>
#include <gobuddy/time_util.h>
#include <string>
#include <vector>
using namespace gobuddy;

void setUp() {}
void tearDown() {}

void test_iso8601_utc() {
  int64_t t = 0;
  TEST_ASSERT_TRUE(parseIso8601Utc("2026-12-19T12:00:00Z", t));
  TEST_ASSERT_EQUAL_INT64(1797681600, t);
  TEST_ASSERT_TRUE(parseIso8601Utc("2027-02-01T00:00:00.000Z", t));
  TEST_ASSERT_EQUAL_INT64(1801440000, t);
  TEST_ASSERT_TRUE(parseIso8601Utc("2028-02-29T23:59:59Z", t));
  TEST_ASSERT_EQUAL_INT64(1835481599, t);
  TEST_ASSERT_FALSE(parseIso8601Utc("2027-02-29T00:00:00Z", t));
  TEST_ASSERT_FALSE(parseIso8601Utc("2026-12-19 12:00:00Z", t));
  TEST_ASSERT_FALSE(parseIso8601Utc("2026-13-01T00:00:00Z", t));
}

void test_utc_labels() {
  char day[8]; char month[11];
  formatMonthDay(1799452800, day, sizeof day);   // 2027-01-09T00:00:00Z
  TEST_ASSERT_EQUAL_STRING("JAN 9", day);
  formatMonthDay(1798761600, day, sizeof day);   // 2027-01-01T00:00:00Z
  TEST_ASSERT_EQUAL_STRING("JAN 1", day);
  formatMonthStart(1797681600, month);           // 2026-12-19T12:00:00Z
  TEST_ASSERT_EQUAL_STRING("2026-12-01", month);
  TEST_ASSERT_EQUAL_INT64(0, utcDayNumber(1797724799) - utcDayNumber(1797638400));
  TEST_ASSERT_EQUAL_INT64(1, utcDayNumber(1797724800) - utcDayNumber(1797638400));
}

static void assertLine(const std::string& expected, const std::string& actual) {
  TEST_ASSERT_EQUAL_STRING(expected.c_str(), actual.c_str());
  TEST_ASSERT_TRUE(actual.size() <= kLineCols);
}

void test_scalar_formats() {
  TEST_ASSERT_EQUAL_STRING("now", formatCountdown(0).c_str());
  TEST_ASSERT_EQUAL_STRING("now", formatCountdown(-5).c_str());
  TEST_ASSERT_EQUAL_STRING("<1m", formatCountdown(30).c_str());
  TEST_ASSERT_EQUAL_STRING("1m", formatCountdown(60).c_str());
  TEST_ASSERT_EQUAL_STRING("4h49m", formatCountdown(4 * 3600 + 49 * 60).c_str());
  TEST_ASSERT_EQUAL_STRING("1d", formatCountdown(86400).c_str());
  TEST_ASSERT_EQUAL_STRING("1d12h", formatCountdown(86400 + 12 * 3600).c_str());
  TEST_ASSERT_EQUAL_STRING("20d17h", formatCountdown(20 * 86400 + 17 * 3600).c_str());

  TEST_ASSERT_EQUAL_STRING("0%", formatPercent(0).c_str());
  TEST_ASSERT_EQUAL_STRING("100%", formatPercent(100).c_str());

  TEST_ASSERT_EQUAL_STRING("$0.00", formatMoney(0).c_str());
  TEST_ASSERT_EQUAL_STRING("<$0.01", formatMoney(1).c_str());
  TEST_ASSERT_EQUAL_STRING("<$0.01", formatMoney(999999).c_str());
  TEST_ASSERT_EQUAL_STRING("$0.01", formatMoney(1000000).c_str());
  TEST_ASSERT_EQUAL_STRING("$12.34", formatMoney(1234000000).c_str());
  TEST_ASSERT_EQUAL_STRING("$50.00", formatMoney(5000000000ULL).c_str());
  TEST_ASSERT_EQUAL_STRING("$1235", formatMoney(123456000000ULL).c_str());

  TEST_ASSERT_EQUAL_STRING("91", formatCompact(91).c_str());
  TEST_ASSERT_EQUAL_STRING("1K", formatCompact(1000).c_str());
  TEST_ASSERT_EQUAL_STRING("1.3K", formatCompact(1250).c_str());
  TEST_ASSERT_EQUAL_STRING("5.7M", formatCompact(5678901).c_str());
  TEST_ASSERT_EQUAL_STRING("1M", formatCompact(999950).c_str());
}

void test_go_lines() {
  const int64_t now = 1797681600;
  GoUsage u;
  u.rolling = {0, false, now + 4 * 3600 + 49 * 60};
  u.weekly = {2, false, now + 86400 + 12 * 3600};
  u.monthly = {1, false, now + 20 * 86400 + 17 * 3600};
  const std::vector<std::string> lines = goLines(u, now);
  TEST_ASSERT_EQUAL_UINT(4, lines.size());
  assertLine("GO        RENEW JAN 9", lines[0]);
  assertLine("5-HOUR   0%  in 4h49m", lines[1]);
  assertLine("WEEKLY   2%  in 1d12h", lines[2]);
  assertLine("MONTHLY  1% in 20d17h", lines[3]);
}

void test_budget_lines() {
  Budget b;
  b.available = true;
  b.limitMicroCents = 5000000000ULL;
  b.spentMicroCents = 0;
  b.resetsAt = 1798761600;
  MonthStats s;
  s.costMicroCents = 1234000000;
  s.requests = 91;
  s.tokens = 5678901;
  const std::vector<std::string> lines = budgetLines(b, s);
  TEST_ASSERT_EQUAL_UINT(5, lines.size());
  assertLine("MONTHLY BUDGET $50.00", lines[0]);
  assertLine("LEFT $50.00/$50.00", lines[1]);
  assertLine("SPENT $0.00 RST JAN 1", lines[2]);
  assertLine("COST $12.34  REQ 4321", lines[3]);
  assertLine("TOKENS 5.7M", lines[4]);
}

void test_lines_fit_edges() {
  const int64_t now = 1797681600;
  GoUsage u;
  u.rolling = {0, false, now};
  u.weekly = {2, false, now + 86400 + 12 * 3600};
  u.monthly = {37, true, now + 20 * 86400 + 17 * 3600};
  std::vector<std::string> go = goLines(u, now);
  assertLine("MONTHLY 100%   20d17h", go[3]);
  TEST_ASSERT_TRUE(go[1].size() == kLineCols);
  TEST_ASSERT_EQUAL_STRING("now", go[1].substr(go[1].size() - 3).c_str());
  for (std::vector<std::string>::const_iterator it = go.begin(); it != go.end(); ++it) {
    TEST_ASSERT_TRUE(it->size() <= kLineCols);
  }

  Budget b;
  b.available = true;
  b.limitMicroCents = 50000000000ULL;   // $500.00
  b.spentMicroCents = 25000000000ULL;   // $250.00
  b.resetsAt = 1798761600;
  MonthStats zero;
  std::vector<std::string> b500 = budgetLines(b, zero);
  assertLine("MONTHLY BUDGET $500", b500[0]);
  assertLine("LEFT $250.00/$500.00", b500[1]);
  assertLine("SPENT $250 RST JAN 1", b500[2]);
  assertLine("COST $0.00  REQ 0", b500[3]);
  assertLine("TOKENS 0", b500[4]);

  b.limitMicroCents = 5000000000ULL;
  b.spentMicroCents = 0;
  MonthStats tiny;
  tiny.costMicroCents = 1;
  tiny.requests = 1250;
  tiny.tokens = 999950;
  std::vector<std::string> bt = budgetLines(b, tiny);
  for (std::vector<std::string>::const_iterator it = bt.begin(); it != bt.end(); ++it) {
    TEST_ASSERT_TRUE(it->size() <= kLineCols);
  }
  assertLine("COST <$0.01  REQ 1.3K", bt[3]);
  assertLine("TOKENS 1M", bt[4]);

  const std::vector<std::string> stats = statsLines(tiny);
  TEST_ASSERT_EQUAL_UINT(2, stats.size());
  assertLine("COST <$0.01  REQ 1.3K", stats[0]);
  assertLine("TOKENS 1M", stats[1]);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_iso8601_utc);
  RUN_TEST(test_utc_labels);
  RUN_TEST(test_scalar_formats);
  RUN_TEST(test_go_lines);
  RUN_TEST(test_budget_lines);
  RUN_TEST(test_lines_fit_edges);
  return UNITY_END();
}
