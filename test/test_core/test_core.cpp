// test/test_core/test_core.cpp
#include <unity.h>
#include <gobuddy/format.h>
#include <gobuddy/json_parse.h>
#include <gobuddy/setup_form.h>
#include <gobuddy/time_util.h>
#include <gobuddy/touch_logic.h>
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
  char day[8];
  formatMonthDay(1799452800, day, sizeof day);   // 2027-01-09T00:00:00Z
  TEST_ASSERT_EQUAL_STRING("JAN 9", day);
  formatMonthDay(1798761600, day, sizeof day);   // 2027-01-01T00:00:00Z
  TEST_ASSERT_EQUAL_STRING("JAN 1", day);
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
  TEST_ASSERT_EQUAL_UINT(3, lines.size());
  assertLine("5-hour   0%     4h49m", lines[0]);
  assertLine("Weekly   2%     1d12h", lines[1]);
  assertLine("Monthly  1%    20d17h", lines[2]);
}

void test_billing_lines() {
  BillingPeriod p;
  TEST_ASSERT_TRUE(parseIso8601Utc("2026-12-09T00:00:00Z", p.startsAt));
  TEST_ASSERT_TRUE(parseIso8601Utc("2027-01-09T00:00:00Z", p.resetsAt));
  const UsageStats s(1234000000, 4321, 5678901);
  const std::vector<std::string> lines = billingLines(p, s);
  TEST_ASSERT_EQUAL_UINT(4, lines.size());
  assertLine("Period  DEC 9 - JAN 9", lines[0]);
  assertLine("Cost           $12.34", lines[1]);
  assertLine("Requests         4321", lines[2]);
  assertLine("Tokens           5.7M", lines[3]);

  BillingPeriod longPeriod;
  TEST_ASSERT_TRUE(parseIso8601Utc("2026-09-30T12:00:00Z", longPeriod.startsAt));
  TEST_ASSERT_TRUE(parseIso8601Utc("2026-10-30T12:00:00Z", longPeriod.resetsAt));
  const std::vector<std::string> longLines = billingLines(longPeriod, UsageStats());
  assertLine("Period  SEP 30-OCT 30", longLines[0]);
}

void test_api_key_share_lines() {
  std::vector<ApiKeyUsage> keys;
  keys.push_back(ApiKeyUsage("ops: ci agent", 50000000));
  keys.push_back(ApiKeyUsage("QA Runner", 300000000));
  keys.push_back(ApiKeyUsage("Tablet", 150000000));
  keys.push_back(ApiKeyUsage("Dev Laptop", 500000000));
  keys.push_back(ApiKeyUsage("Idle", 0));
  TEST_ASSERT_EQUAL_UINT(1, apiKeyPageCount(keys));
  const std::vector<std::string> lines = apiKeyShareLines(keys, 0);
  TEST_ASSERT_EQUAL_UINT(4, lines.size());
  assertLine("Dev Laptop 50%  $5.00", lines[0]);
  assertLine("QA Runner  30%  $3.00", lines[1]);
  assertLine("Tablet     15%  $1.50", lines[2]);
  assertLine("ops: ci ag  5%  $0.50", lines[3]);

  std::vector<ApiKeyUsage> many;
  many.push_back(ApiKeyUsage("A", 4000000000ULL));
  many.push_back(ApiKeyUsage("B", 2000000000ULL));
  many.push_back(ApiKeyUsage("C", 1000000000ULL));
  many.push_back(ApiKeyUsage("D", 800000000ULL));
  many.push_back(ApiKeyUsage("E", 500000000ULL));
  many.push_back(ApiKeyUsage("F", 400000000ULL));
  many.push_back(ApiKeyUsage("G", 300000000ULL));
  TEST_ASSERT_EQUAL_UINT(2, apiKeyPageCount(many));
  const std::vector<std::string> first = apiKeyShareLines(many, 0);
  TEST_ASSERT_EQUAL_UINT(5, first.size());
  assertLine("A          44% $40.00", first[0]);
  assertLine("B          22% $20.00", first[1]);
  assertLine("C          11% $10.00", first[2]);
  assertLine("D           9%  $8.00", first[3]);
  assertLine("E           6%  $5.00", first[4]);
  const std::vector<std::string> second = apiKeyShareLines(many, 1);
  TEST_ASSERT_EQUAL_UINT(2, second.size());
  assertLine("F           4%  $4.00", second[0]);
  assertLine("G           3%  $3.00", second[1]);
  const std::vector<std::string> clamped = apiKeyShareLines(many, 99);
  TEST_ASSERT_EQUAL_UINT(2, clamped.size());
  assertLine("F           4%  $4.00", clamped[0]);

  std::vector<ApiKeyUsage> huge;
  huge.push_back(ApiKeyUsage("Very long api key name", 1234567800000000ULL));
  const std::vector<std::string> big = apiKeyShareLines(huge, 0);
  TEST_ASSERT_EQUAL_UINT(1, big.size());
  assertLine("Very long 100% $12.3M", big[0]);

  std::vector<ApiKeyUsage> ninetyNine;
  ninetyNine.push_back(ApiKeyUsage("Big", 9999000000ULL));
  const std::vector<std::string> maxCost = apiKeyShareLines(ninetyNine, 0);
  TEST_ASSERT_EQUAL_UINT(1, maxCost.size());
  assertLine("Big       100% $99.99", maxCost[0]);

  std::vector<ApiKeyUsage> none;
  TEST_ASSERT_EQUAL_UINT(1, apiKeyPageCount(none));
  const std::vector<std::string> empty = apiKeyShareLines(none, 0);
  TEST_ASSERT_EQUAL_UINT(1, empty.size());
  assertLine("NO API KEY USAGE", empty[0]);
  none.push_back(ApiKeyUsage("Idle", 0));
  TEST_ASSERT_EQUAL_UINT(1, apiKeyPageCount(none));
  const std::vector<std::string> zero = apiKeyShareLines(none, 0);
  TEST_ASSERT_EQUAL_UINT(1, zero.size());
  assertLine("NO API KEY USAGE", zero[0]);
}

void test_api_key_token_share_lines() {
  std::vector<ApiKeyUsage> keys;
  keys.push_back(ApiKeyUsage("ops: ci agent", 50000000, 5000000));
  keys.push_back(ApiKeyUsage("QA Runner", 300000000, 30000000));
  keys.push_back(ApiKeyUsage("Tablet", 150000000, 15000000));
  keys.push_back(ApiKeyUsage("Dev Laptop", 500000000, 50000000));
  keys.push_back(ApiKeyUsage("Idle", 0, 0));
  TEST_ASSERT_EQUAL_UINT(1, apiKeyTokenPageCount(keys));
  const std::vector<std::string> lines = apiKeyTokenShareLines(keys, 0);
  TEST_ASSERT_EQUAL_UINT(4, lines.size());
  assertLine("Dev Laptop 50%  50.0M", lines[0]);
  assertLine("QA Runner  30%  30.0M", lines[1]);
  assertLine("Tablet     15%  15.0M", lines[2]);
  assertLine("ops: ci ag  5%   5.0M", lines[3]);

  std::vector<ApiKeyUsage> many;
  many.push_back(ApiKeyUsage("A", 0, 4000000000ULL));
  many.push_back(ApiKeyUsage("B", 0, 2000000000ULL));
  many.push_back(ApiKeyUsage("C", 0, 1000000000ULL));
  many.push_back(ApiKeyUsage("D", 0, 800000000ULL));
  many.push_back(ApiKeyUsage("E", 0, 500000000ULL));
  many.push_back(ApiKeyUsage("F", 0, 400000000ULL));
  many.push_back(ApiKeyUsage("G", 0, 300000000ULL));
  TEST_ASSERT_EQUAL_UINT(2, apiKeyTokenPageCount(many));
  const std::vector<std::string> first = apiKeyTokenShareLines(many, 0);
  TEST_ASSERT_EQUAL_UINT(5, first.size());
  assertLine("A          44%   4.0B", first[0]);
  assertLine("B          22%   2.0B", first[1]);
  assertLine("C          11%   1.0B", first[2]);
  assertLine("D           9% 800.0M", first[3]);
  assertLine("E           6% 500.0M", first[4]);
  const std::vector<std::string> second = apiKeyTokenShareLines(many, 1);
  TEST_ASSERT_EQUAL_UINT(2, second.size());
  assertLine("F           4% 400.0M", second[0]);
  assertLine("G           3% 300.0M", second[1]);
  const std::vector<std::string> clamped = apiKeyTokenShareLines(many, 99);
  TEST_ASSERT_EQUAL_UINT(2, clamped.size());
  assertLine("F           4% 400.0M", clamped[0]);

  std::vector<ApiKeyUsage> tokenOnly;
  tokenOnly.push_back(ApiKeyUsage("Free Key", 0, 1234000));
  const std::vector<std::string> tokenOnlyLines = apiKeyTokenShareLines(tokenOnly, 0);
  TEST_ASSERT_EQUAL_UINT(1, tokenOnlyLines.size());
  assertLine("Free Key  100%   1.2M", tokenOnlyLines[0]);

  std::vector<ApiKeyUsage> costOnly;
  costOnly.push_back(ApiKeyUsage("Paid Key", 100000000, 0));
  TEST_ASSERT_EQUAL_UINT(1, apiKeyTokenPageCount(costOnly));
  const std::vector<std::string> none = apiKeyTokenShareLines(costOnly, 0);
  TEST_ASSERT_EQUAL_UINT(1, none.size());
  assertLine("NO API KEY USAGE", none[0]);
}

void test_lines_fit_edges() {
  const int64_t now = 1797681600;
  GoUsage u;
  u.rolling = {0, false, now};
  u.weekly = {2, false, now + 86400 + 12 * 3600};
  u.monthly = {37, true, now + 20 * 86400 + 17 * 3600};
  std::vector<std::string> go = goLines(u, now);
  assertLine("Monthly 100%   20d17h", go[2]);
  TEST_ASSERT_TRUE(go[0].size() == kLineCols);
  TEST_ASSERT_EQUAL_STRING("now", go[0].substr(go[0].size() - 3).c_str());
  for (std::vector<std::string>::const_iterator it = go.begin(); it != go.end(); ++it) {
    TEST_ASSERT_TRUE(it->size() <= kLineCols);
  }

  BillingPeriod p;
  TEST_ASSERT_TRUE(parseIso8601Utc("2026-12-09T00:00:00Z", p.startsAt));
  TEST_ASSERT_TRUE(parseIso8601Utc("2027-01-09T00:00:00Z", p.resetsAt));
  UsageStats zero;
  std::vector<std::string> z = billingLines(p, zero);
  TEST_ASSERT_EQUAL_UINT(4, z.size());
  assertLine("Period  DEC 9 - JAN 9", z[0]);
  assertLine("Cost            $0.00", z[1]);
  assertLine("Requests            0", z[2]);
  assertLine("Tokens              0", z[3]);

  UsageStats tiny(1, 1250, 999950);
  std::vector<std::string> bt = billingLines(p, tiny);
  for (std::vector<std::string>::const_iterator it = bt.begin(); it != bt.end(); ++it) {
    TEST_ASSERT_TRUE(it->size() <= kLineCols);
  }
  assertLine("Cost           <$0.01", bt[1]);
  assertLine("Requests         1250", bt[2]);
  assertLine("Tokens             1M", bt[3]);

  UsageStats thousands(1234000000, 9999, 5678901);
  std::vector<std::string> k = billingLines(p, thousands);
  assertLine("Requests         9999", k[2]);

  UsageStats huge(123456000000ULL, 9999999999999ULL, 123456789012345ULL);
  std::vector<std::string> h = billingLines(p, huge);
  for (std::vector<std::string>::const_iterator it = h.begin(); it != h.end(); ++it) {
    TEST_ASSERT_TRUE(it->size() <= kLineCols);
  }
}

void test_parse_state_json() {
  const char* json =
      "{\"go\":{"
      "\"rolling\":{\"percent\":3,\"resets_at\":\"2026-12-19T12:00:00.000Z\"},"
      "\"weekly\":{\"percent\":37,\"resets_at\":\"2027-02-01T00:00:00.000Z\"},"
      "\"monthly\":{\"percent\":100,\"resets_at\":\"2028-02-29T23:59:59Z\"}},"
      "\"billing\":{\"period_start\":\"2026-12-09T00:00:00Z\","
      "\"period_reset\":\"2027-01-09T00:00:00Z\","
      "\"cost_micro_cents\":1234000000,\"requests\":4321,\"tokens\":5678901},"
      "\"api_keys\":["
      "{\"name\":\"Dev Laptop\",\"share_percent\":50,\"cost_micro_cents\":500000000,\"cost_usd\":5,\"tokens\":50000000},"
      "{\"name\":\"QA Runner\",\"share_percent\":30,\"cost_micro_cents\":300000000,\"cost_usd\":3,\"tokens\":30000000}],"
      "\"unknown\":\"ignored\"}";
  StateUpdate update;
  TEST_ASSERT_TRUE(parseStateJson(json, update));
  TEST_ASSERT_TRUE(update.hasGo);
  TEST_ASSERT_TRUE(update.hasBilling);
  TEST_ASSERT_TRUE(update.hasKeys);
  TEST_ASSERT_EQUAL_INT(3, update.go.rolling.percent);
  TEST_ASSERT_EQUAL_INT64(1797681600, update.go.rolling.resetsAt);
  TEST_ASSERT_EQUAL_INT(100, update.go.monthly.percent);
  TEST_ASSERT_FALSE(update.go.monthly.limited);
  int64_t expectedStart = 0;
  TEST_ASSERT_TRUE(parseIso8601Utc("2026-12-09T00:00:00Z", expectedStart));
  TEST_ASSERT_EQUAL_INT64(expectedStart, update.period.startsAt);
  TEST_ASSERT_EQUAL_UINT64(1234000000, update.stats.costMicroCents);
  TEST_ASSERT_EQUAL_UINT64(4321, update.stats.requests);
  TEST_ASSERT_EQUAL_UINT64(5678901, update.stats.tokens);
  TEST_ASSERT_EQUAL_UINT(2, update.keys.size());
  TEST_ASSERT_EQUAL_STRING("Dev Laptop", update.keys[0].name.c_str());
  TEST_ASSERT_EQUAL_UINT64(500000000, update.keys[0].costMicroCents);
  TEST_ASSERT_EQUAL_UINT64(50000000, update.keys[0].tokens);
  TEST_ASSERT_EQUAL_STRING("QA Runner", update.keys[1].name.c_str());
  TEST_ASSERT_EQUAL_UINT64(300000000, update.keys[1].costMicroCents);
  TEST_ASSERT_EQUAL_UINT64(30000000, update.keys[1].tokens);

  StateUpdate legacyKeys;
  TEST_ASSERT_TRUE(parseStateJson(
      "{\"api_keys\":[{\"name\":\"Legacy\",\"cost_micro_cents\":1}]}", legacyKeys));
  TEST_ASSERT_EQUAL_UINT(1, legacyKeys.keys.size());
  TEST_ASSERT_EQUAL_STRING("Legacy", legacyKeys.keys[0].name.c_str());
  TEST_ASSERT_EQUAL_UINT64(0, legacyKeys.keys[0].tokens);

  StateUpdate empty;
  TEST_ASSERT_TRUE(parseStateJson("{}", empty));
  TEST_ASSERT_FALSE(empty.hasGo);
  TEST_ASSERT_FALSE(empty.hasBilling);
  TEST_ASSERT_FALSE(empty.hasKeys);

  StateUpdate keysOnly;
  TEST_ASSERT_TRUE(parseStateJson("{\"api_keys\":[]}", keysOnly));
  TEST_ASSERT_FALSE(keysOnly.hasGo);
  TEST_ASSERT_FALSE(keysOnly.hasBilling);
  TEST_ASSERT_TRUE(keysOnly.hasKeys);
  TEST_ASSERT_EQUAL_UINT(0, keysOnly.keys.size());

  StateUpdate partial;
  TEST_ASSERT_TRUE(parseStateJson(
      "{\"billing\":{\"period_start\":\"2026-12-09T00:00:00Z\","
      "\"period_reset\":\"2027-01-09T00:00:00Z\","
      "\"cost_micro_cents\":\"1234000000\",\"requests\":\"4321\",\"tokens\":5678901}}",
      partial));
  TEST_ASSERT_FALSE(partial.hasGo);
  TEST_ASSERT_TRUE(partial.hasBilling);
  TEST_ASSERT_FALSE(partial.hasKeys);
  TEST_ASSERT_EQUAL_UINT64(1234000000, partial.stats.costMicroCents);
  TEST_ASSERT_EQUAL_UINT64(4321, partial.stats.requests);

  StateUpdate before;
  before.hasGo = true;
  before.go.rolling.percent = 42;
  const char* bad[] = {
      "not json",
      "[]",
      "{\"go\":{\"rolling\":{\"percent\":1,\"resets_at\":\"2026-12-19T12:00:00Z\"}}}",
      "{\"go\":{\"rolling\":{\"percent\":1,\"resets_at\":\"bad\"},"
      "\"weekly\":{\"percent\":1,\"resets_at\":\"2026-12-19T12:00:00Z\"},"
      "\"monthly\":{\"percent\":1,\"resets_at\":\"2026-12-19T12:00:00Z\"}}}",
      "{\"billing\":{\"period_start\":\"2026-12-09T00:00:00Z\"}}",
      "{\"api_keys\":[{\"name\":\"x\"}]}",
      "{\"api_keys\":[{\"name\":\"x\",\"cost_micro_cents\":-1}]}",
      "{\"api_keys\":[{\"name\":\"x\",\"cost_micro_cents\":0,\"tokens\":-1}]}",
      "{\"api_keys\":{}}",
  };
  for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i) {
    TEST_ASSERT_FALSE_MESSAGE(parseStateJson(bad[i], before), bad[i]);
    TEST_ASSERT_TRUE(before.hasGo);
    TEST_ASSERT_FALSE(before.hasBilling);
    TEST_ASSERT_FALSE(before.hasKeys);
    TEST_ASSERT_EQUAL_INT(42, before.go.rolling.percent);
  }
}

void test_parse_status_json() {
  StatusUpdate s;
  TEST_ASSERT_TRUE(parseStatusJson(
      "{\"go\":{\"state\":\"ok\",\"code\":0},"
      "\"stats\":{\"state\":\"stale\",\"code\":0},"
      "\"keys\":{\"state\":\"auth\",\"code\":403}}",
      s));
  TEST_ASSERT_TRUE(s.go.state == SourceState::Ok);
  TEST_ASSERT_EQUAL_INT(0, s.go.code);
  TEST_ASSERT_TRUE(s.stats.state == SourceState::Stale);
  TEST_ASSERT_TRUE(s.keys.state == SourceState::Auth);
  TEST_ASSERT_EQUAL_INT(403, s.keys.code);

  TEST_ASSERT_TRUE(parseStatusJson(
      "{\"go\":{\"state\":\"auth\",\"code\":0},"
      "\"stats\":{\"state\":\"ok\",\"code\":0},"
      "\"keys\":{\"state\":\"stale\",\"code\":0}}",
      s));
  TEST_ASSERT_TRUE(s.go.state == SourceState::Auth);
  TEST_ASSERT_EQUAL_INT(0, s.go.code);

  const char* bad[] = {
      "not json",
      "[]",
      "{}",
      "{\"go\":{\"state\":\"ok\",\"code\":0},\"stats\":{\"state\":\"ok\",\"code\":0}}",
      "{\"go\":{\"state\":\"bogus\",\"code\":0},\"stats\":{\"state\":\"ok\",\"code\":0},"
      "\"keys\":{\"state\":\"ok\",\"code\":0}}",
      "{\"go\":{\"state\":\"ok\",\"code\":-1},\"stats\":{\"state\":\"ok\",\"code\":0},"
      "\"keys\":{\"state\":\"ok\",\"code\":0}}",
      "{\"go\":{\"state\":\"ok\"},\"stats\":{\"state\":\"ok\",\"code\":0},"
      "\"keys\":{\"state\":\"ok\",\"code\":0}}",
  };
  for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i) {
    TEST_ASSERT_FALSE(parseStatusJson(bad[i], s));
    TEST_ASSERT_TRUE(s.go.state == SourceState::Auth);
    TEST_ASSERT_EQUAL_INT(0, s.go.code);
  }
}

void test_touch_logic() {
  TouchLogic a;
  TEST_ASSERT_TRUE(a.update(false, 0) == TouchLogic::Event::None);
  TEST_ASSERT_TRUE(a.update(true, 100) == TouchLogic::Event::None);
  TEST_ASSERT_TRUE(a.update(false, 1099) == TouchLogic::Event::Tap);

  TouchLogic b;
  b.update(true, 100);
  TEST_ASSERT_TRUE(b.update(false, 1100) == TouchLogic::Event::None);

  TouchLogic c;
  c.update(true, 100);
  TEST_ASSERT_TRUE(c.update(true, 1500) == TouchLogic::Event::None);
  TEST_ASSERT_TRUE(c.update(false, 1600) == TouchLogic::Event::None);

  TouchLogic d;
  d.update(true, 100);
  TEST_ASSERT_TRUE(d.update(true, 3099) == TouchLogic::Event::ScreenSaver);
  TEST_ASSERT_TRUE(d.update(true, 10099) == TouchLogic::Event::None);
  TEST_ASSERT_TRUE(d.update(true, 10100) == TouchLogic::Event::OpenSetup);
  TEST_ASSERT_TRUE(d.update(true, 20000) == TouchLogic::Event::None);
  TEST_ASSERT_TRUE(d.update(false, 20100) == TouchLogic::Event::None);
  // A fresh hold after release needs another full 10 s.
  TEST_ASSERT_TRUE(d.update(true, 30000) == TouchLogic::Event::None);
  TEST_ASSERT_TRUE(d.update(true, 39999) == TouchLogic::Event::ScreenSaver);
  TEST_ASSERT_TRUE(d.update(true, 40000) == TouchLogic::Event::OpenSetup);

  TouchLogic e;
  e.update(true, 5000);
  int opens = 0;
  int screenSavers = 0;
  for (uint32_t t = 5010; t <= 16000; t += 10) {
    const TouchLogic::Event event = e.update(true, t);
    if (event == TouchLogic::Event::OpenSetup) {
      ++opens;
    } else if (event == TouchLogic::Event::ScreenSaver) {
      ++screenSavers;
    }
  }
  TEST_ASSERT_EQUAL_INT(1, opens);
  TEST_ASSERT_EQUAL_INT(1, screenSavers);

  TouchLogic screenSaver;
  screenSaver.update(true, 100);
  TEST_ASSERT_TRUE(screenSaver.update(true, 2099) == TouchLogic::Event::None);
  TEST_ASSERT_TRUE(screenSaver.update(true, 2100) == TouchLogic::Event::ScreenSaver);
  TEST_ASSERT_TRUE(screenSaver.update(true, 2500) == TouchLogic::Event::None);
  TEST_ASSERT_TRUE(screenSaver.update(false, 2600) == TouchLogic::Event::None);
  // A fresh 2 s hold after release emits ScreenSaver again.
  TEST_ASSERT_TRUE(screenSaver.update(true, 3000) == TouchLogic::Event::None);
  TEST_ASSERT_TRUE(screenSaver.update(true, 4999) == TouchLogic::Event::None);
  TEST_ASSERT_TRUE(screenSaver.update(true, 5000) == TouchLogic::Event::ScreenSaver);
  TEST_ASSERT_TRUE(screenSaver.update(true, 12999) == TouchLogic::Event::None);
  TEST_ASSERT_TRUE(screenSaver.update(true, 13000) == TouchLogic::Event::OpenSetup);
  TEST_ASSERT_TRUE(screenSaver.update(true, 13100) == TouchLogic::Event::None);

  TouchLogic skipToSetup;
  skipToSetup.update(true, 100);
  TEST_ASSERT_TRUE(skipToSetup.update(true, 10200) == TouchLogic::Event::OpenSetup);
  TEST_ASSERT_TRUE(skipToSetup.update(true, 10300) == TouchLogic::Event::None);
}

void test_setup_form_merge_and_escape() {
  const SetupFormValues current("TestNet", "wifi-pass", "mqtt.local", "1883", "opencode-go-buddy");
  SetupFormValues out;

  TEST_ASSERT_TRUE(mergeSetupForm(
                       current,
                       SetupFormValues("TestNet", "", "mqtt.local", "1883", "opencode-go-buddy"), out) ==
                   SetupFormError::None);
  TEST_ASSERT_EQUAL_STRING("TestNet", out.ssid.c_str());
  TEST_ASSERT_EQUAL_STRING("wifi-pass", out.wifiPass.c_str());
  TEST_ASSERT_EQUAL_STRING("mqtt.local", out.mqttHost.c_str());
  TEST_ASSERT_EQUAL_STRING("1883", out.mqttPort.c_str());
  TEST_ASSERT_EQUAL_STRING("opencode-go-buddy", out.mqttBaseTopic.c_str());

  TEST_ASSERT_TRUE(mergeSetupForm(
                       current,
                       SetupFormValues("  NewNet  ", "", "  mqtt.local  ", " 01884 ", " /home/buddy/ "), out) ==
                   SetupFormError::None);
  TEST_ASSERT_EQUAL_STRING("NewNet", out.ssid.c_str());
  TEST_ASSERT_EQUAL_STRING("", out.wifiPass.c_str());
  TEST_ASSERT_EQUAL_STRING("mqtt.local", out.mqttHost.c_str());
  TEST_ASSERT_EQUAL_STRING("1884", out.mqttPort.c_str());
  TEST_ASSERT_EQUAL_STRING("home/buddy", out.mqttBaseTopic.c_str());

  TEST_ASSERT_TRUE(mergeSetupForm(
                       current,
                       SetupFormValues("TestNet", " new pass ", "broker", "1", "a/b_c-1.2"), out) ==
                   SetupFormError::None);
  TEST_ASSERT_EQUAL_STRING(" new pass ", out.wifiPass.c_str());
  TEST_ASSERT_EQUAL_STRING("1", out.mqttPort.c_str());
  TEST_ASSERT_EQUAL_STRING("a/b_c-1.2", out.mqttBaseTopic.c_str());

  TEST_ASSERT_TRUE(mergeSetupForm(
                       current,
                       SetupFormValues("TestNet", "", "broker", "65535", "opencode-go-buddy"), out) ==
                   SetupFormError::None);
  TEST_ASSERT_EQUAL_STRING("65535", out.mqttPort.c_str());

  TEST_ASSERT_TRUE(mergeSetupForm(current, SetupFormValues("", "", "broker", "1883", "topic"), out) ==
                   SetupFormError::SsidRequired);
  TEST_ASSERT_TRUE(mergeSetupForm(current, SetupFormValues(std::string(33, 'a'), "", "broker", "1883", "topic"), out) ==
                   SetupFormError::SsidTooLong);
  TEST_ASSERT_TRUE(mergeSetupForm(current, SetupFormValues("TestNet", std::string(65, 'p'), "broker", "1883", "topic"), out) ==
                   SetupFormError::PasswordTooLong);
  TEST_ASSERT_TRUE(mergeSetupForm(current, SetupFormValues("TestNet", "", "", "1883", "topic"), out) ==
                   SetupFormError::MqttHostRequired);
  TEST_ASSERT_TRUE(mergeSetupForm(current, SetupFormValues("TestNet", "", "   ", "1883", "topic"), out) ==
                   SetupFormError::MqttHostRequired);
  TEST_ASSERT_TRUE(mergeSetupForm(current, SetupFormValues("TestNet", "", std::string(254, 'h'), "1883", "topic"), out) ==
                   SetupFormError::MqttHostTooLong);
  TEST_ASSERT_TRUE(mergeSetupForm(current, SetupFormValues("TestNet", "", "http://broker", "1883", "topic"), out) ==
                   SetupFormError::MqttHostInvalid);
  TEST_ASSERT_TRUE(mergeSetupForm(current, SetupFormValues("TestNet", "", "bad host", "1883", "topic"), out) ==
                   SetupFormError::MqttHostInvalid);
  const char* badPorts[] = {"", "0", "65536", "abc", "1883x", "-1", "  "};
  for (size_t i = 0; i < sizeof(badPorts) / sizeof(badPorts[0]); ++i) {
    TEST_ASSERT_TRUE(mergeSetupForm(current, SetupFormValues("TestNet", "", "broker", badPorts[i], "topic"), out) ==
                     SetupFormError::MqttPortInvalid);
  }
  TEST_ASSERT_TRUE(mergeSetupForm(current, SetupFormValues("TestNet", "", "broker", "1883", ""), out) ==
                   SetupFormError::TopicRequired);
  TEST_ASSERT_TRUE(mergeSetupForm(current, SetupFormValues("TestNet", "", "broker", "1883", " / "), out) ==
                   SetupFormError::TopicRequired);
  TEST_ASSERT_TRUE(mergeSetupForm(current, SetupFormValues("TestNet", "", "broker", "1883", std::string(129, 't')), out) ==
                   SetupFormError::TopicTooLong);
  const char* badTopics[] = {"bad topic", "foo/#", "foo+bar", "caf\u00e9"};
  for (size_t i = 0; i < sizeof(badTopics) / sizeof(badTopics[0]); ++i) {
    TEST_ASSERT_TRUE(mergeSetupForm(current, SetupFormValues("TestNet", "", "broker", "1883", badTopics[i]), out) ==
                     SetupFormError::TopicInvalid);
  }
  TEST_ASSERT_TRUE(mergeSetupForm(current, SetupFormValues("TestNet", "", "bad\nhost", "1883", "topic"), out) ==
                   SetupFormError::ControlChar);
  TEST_ASSERT_TRUE(mergeSetupForm(current, SetupFormValues("TestNet", "bad\npass", "broker", "1883", "topic"), out) ==
                   SetupFormError::ControlChar);
  TEST_ASSERT_TRUE(mergeSetupForm(SetupFormValues(), SetupFormValues("TestNet", "p", "broker", "1883", "topic"), out) ==
                   SetupFormError::None);

  TEST_ASSERT_EQUAL_STRING("a&amp;b&lt;c&gt;&quot;d&quot;&#39;e&#39;",
                           htmlEscape("a&b<c>\"d\"'e'").c_str());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_iso8601_utc);
  RUN_TEST(test_utc_labels);
  RUN_TEST(test_scalar_formats);
  RUN_TEST(test_go_lines);
  RUN_TEST(test_billing_lines);
  RUN_TEST(test_api_key_share_lines);
  RUN_TEST(test_api_key_token_share_lines);
  RUN_TEST(test_lines_fit_edges);
  RUN_TEST(test_parse_state_json);
  RUN_TEST(test_parse_status_json);
  RUN_TEST(test_touch_logic);
  RUN_TEST(test_setup_form_merge_and_escape);
  return UNITY_END();
}
