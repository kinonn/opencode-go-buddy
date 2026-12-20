// test/test_core/test_core.cpp
#include <unity.h>
#include <gobuddy/console_state.h>
#include <gobuddy/format.h>
#include <gobuddy/http_wire.h>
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
  char day[8]; char month[11]; char date[11];
  formatMonthDay(1799452800, day, sizeof day);   // 2027-01-09T00:00:00Z
  TEST_ASSERT_EQUAL_STRING("JAN 9", day);
  formatMonthDay(1798761600, day, sizeof day);   // 2027-01-01T00:00:00Z
  TEST_ASSERT_EQUAL_STRING("JAN 1", day);
  formatMonthStart(1797681600, month);           // 2026-12-19T12:00:00Z
  TEST_ASSERT_EQUAL_STRING("2026-12-01", month);
  formatUtcDate(1797681600, date);               // 2026-12-19T12:00:00Z
  TEST_ASSERT_EQUAL_STRING("2026-12-19", date);
  formatUtcDate(1798761600, date);               // 2027-01-01T00:00:00Z
  TEST_ASSERT_EQUAL_STRING("2027-01-01", date);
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

void test_parse_go_usage_json() {
  const char* ok =
      "{\"usage\":{"
      "\"rolling\":{\"status\":\"ok\",\"percent\":0,\"resetsAt\":\"2026-12-19T12:00:00.000Z\"},"
      "\"weekly\":{\"status\":\"rate-limited\",\"percent\":37,\"resetsAt\":\"2026-12-21T00:00:00Z\"},"
      "\"monthly\":{\"status\":\"weird\",\"percent\":150,\"resetsAt\":\"2027-01-09T00:00:00Z\"}}}";
  GoUsage u;
  TEST_ASSERT_TRUE(parseGoUsageJson(ok, u));
  TEST_ASSERT_EQUAL_INT(0, u.rolling.percent);
  TEST_ASSERT_FALSE(u.rolling.limited);
  TEST_ASSERT_EQUAL_INT64(1797681600, u.rolling.resetsAt);
  TEST_ASSERT_TRUE(u.weekly.limited);
  TEST_ASSERT_EQUAL_INT(100, u.weekly.percent);
  TEST_ASSERT_FALSE(u.monthly.limited);
  TEST_ASSERT_EQUAL_INT(100, u.monthly.percent);
  TEST_ASSERT_EQUAL_INT64(1799452800, u.monthly.resetsAt);

  const GoUsage before = u;
  const char* missing = "{\"usage\":{\"rolling\":{\"status\":\"ok\",\"percent\":5,\"resetsAt\":\"2026-12-19T12:00:00Z\"}}}";
  TEST_ASSERT_FALSE(parseGoUsageJson(missing, u));
  TEST_ASSERT_EQUAL_INT(before.monthly.percent, u.monthly.percent);
  TEST_ASSERT_FALSE(parseGoUsageJson("not json", u));
  TEST_ASSERT_FALSE(parseGoUsageJson("{\"usage\":[]}", u));
}

void test_parse_usage_summary_json() {
  const char* json =
      "{\"totalRequests\":4321,\"totalInputTokens\":100,\"totalOutputTokens\":20,"
      "\"totalCacheReadTokens\":5678000,\"totalCacheWrite5mTokens\":30,"
      "\"totalCacheWrite1hTokens\":3,\"totalCostMicroCents\":1234000000,"
      "\"services\":[{\"service\":\"inference\",\"totalRequests\":1,\"totalCostMicroCents\":2}],"
      "\"comparison\":{\"current\":{\"totalCostMicroCents\":999,\"totalTokens\":999}}}";
  MonthStats s;
  TEST_ASSERT_TRUE(parseUsageSummaryJson(json, s) == ParseStatus::Ok);
  TEST_ASSERT_EQUAL_UINT64(4321, s.requests);
  TEST_ASSERT_EQUAL_UINT64(1234000000, s.costMicroCents);
  TEST_ASSERT_EQUAL_UINT64(5678901, s.tokens);

  const char* encoded =
      "{\"totalRequests\":\"12\",\"totalCostMicroCents\":\"45000000\","
      "\"totalInputTokens\":\"7\",\"totalOutputTokens\":null}";
  TEST_ASSERT_TRUE(parseUsageSummaryJson(encoded, s) == ParseStatus::Ok);
  TEST_ASSERT_EQUAL_UINT64(12, s.requests);
  TEST_ASSERT_EQUAL_UINT64(45000000, s.costMicroCents);
  TEST_ASSERT_EQUAL_UINT64(7, s.tokens);

  const char* wide =
      "{\"totalRequests\":2,\"totalCostMicroCents\":5000000000,"
      "\"totalCacheReadTokens\":3000000000}";
  TEST_ASSERT_TRUE(parseUsageSummaryJson(wide, s) == ParseStatus::Ok);
  TEST_ASSERT_EQUAL_UINT64(5000000000ULL, s.costMicroCents);
  TEST_ASSERT_EQUAL_UINT64(3000000000ULL, s.tokens);

  const MonthStats before = s;
  TEST_ASSERT_TRUE(parseUsageSummaryJson("{\"totalCostMicroCents\":1}", s) == ParseStatus::Invalid);
  TEST_ASSERT_TRUE(parseUsageSummaryJson(
      "{\"totalRequests\":1,\"totalCostMicroCents\":1,\"totalInputTokens\":-1}", s) ==
      ParseStatus::Invalid);
  TEST_ASSERT_TRUE(parseUsageSummaryJson(
      "{\"totalRequests\":1,\"totalCostMicroCents\":1,"
      "\"totalInputTokens\":18446744073709551615,\"totalOutputTokens\":1}", s) ==
      ParseStatus::Invalid);
  TEST_ASSERT_TRUE(parseUsageSummaryJson("nope", s) == ParseStatus::Invalid);
  TEST_ASSERT_EQUAL_UINT64(before.requests, s.requests);
  TEST_ASSERT_EQUAL_UINT64(before.costMicroCents, s.costMicroCents);
  TEST_ASSERT_EQUAL_UINT64(before.tokens, s.tokens);
}

void test_parse_identity_json() {
  IdentityInfo info;
  const char* personal =
      "{\"workspace\":{\"id\":\"wrk_1\",\"name\":\"Home\"},"
      "\"credential\":{\"kind\":\"personal_key\",\"user\":{\"id\":\"user_me\",\"email\":\"a@b.c\"}}}";
  TEST_ASSERT_TRUE(parseIdentityJson(personal, info));
  TEST_ASSERT_TRUE(info.personalKey);
  TEST_ASSERT_EQUAL_STRING("user_me", info.userId.c_str());
  TEST_ASSERT_EQUAL_STRING("wrk_1", info.workspaceId.c_str());

  const char* service =
      "{\"workspace\":{\"id\":\"wrk_1\"},"
      "\"credential\":{\"kind\":\"service_key\",\"service_account\":{\"id\":\"svcacct_1\"}}}";
  TEST_ASSERT_TRUE(parseIdentityJson(service, info));
  TEST_ASSERT_FALSE(info.personalKey);

  TEST_ASSERT_FALSE(parseIdentityJson("{\"workspace\":{\"id\":\"wrk_1\"}}", info));
  TEST_ASSERT_FALSE(parseIdentityJson("oops", info));
  TEST_ASSERT_FALSE(parseIdentityJson(
      "{\"workspace\":{\"id\":\"wrk_1\"},\"credential\":{\"kind\":\"personal_key\"}}", info));
}

void test_parse_current_budgets_json() {
  Budget b;
  const char* one =
      "[{\"ruleID\":\"rule_1\",\"limitDollars\":50,\"spentDollars\":12.34,"
      "\"coverage\":\"all\",\"per\":\"set\",\"resetsAt\":\"2027-01-01T00:00:00.000Z\"}]";
  TEST_ASSERT_TRUE(parseCurrentBudgetsJson(one, b) == ParseStatus::Ok);
  TEST_ASSERT_TRUE(b.available);
  TEST_ASSERT_EQUAL_UINT64(5000000000ULL, b.limitMicroCents);
  TEST_ASSERT_EQUAL_UINT64(1234000000ULL, b.spentMicroCents);
  TEST_ASSERT_EQUAL_INT64(1798761600, b.resetsAt);
  TEST_ASSERT_EQUAL_UINT64(3766000000ULL, b.leftMicroCents());

  const char* several =
      "[{\"limitDollars\":100,\"spentDollars\":10,\"coverage\":\"all\",\"resetsAt\":\"2027-01-01T00:00:00Z\"},"
      "{\"limitDollars\":5,\"spentDollars\":4,\"coverage\":\"models\",\"resetsAt\":\"2027-01-01T00:00:00Z\"},"
      "{\"limitDollars\":50,\"spentDollars\":49.5,\"coverage\":\"all\",\"resetsAt\":\"2027-01-01T00:00:00Z\"}]";
  TEST_ASSERT_TRUE(parseCurrentBudgetsJson(several, b) == ParseStatus::Ok);
  TEST_ASSERT_EQUAL_UINT64(5000000000ULL, b.limitMicroCents);
  TEST_ASSERT_EQUAL_UINT64(4950000000ULL, b.spentMicroCents);

  const char* noAll =
      "[{\"limitDollars\":20,\"spentDollars\":5,\"coverage\":\"models\",\"resetsAt\":\"2027-01-01T00:00:00Z\"}]";
  TEST_ASSERT_TRUE(parseCurrentBudgetsJson(noAll, b) == ParseStatus::Ok);
  TEST_ASSERT_EQUAL_UINT64(1500000000ULL, b.leftMicroCents());

  TEST_ASSERT_TRUE(parseCurrentBudgetsJson("[]", b) == ParseStatus::Unavailable);
  TEST_ASSERT_TRUE(parseCurrentBudgetsJson("{}", b) == ParseStatus::Invalid);
  TEST_ASSERT_TRUE(parseCurrentBudgetsJson("[{\"limitDollars\":-1,\"spentDollars\":0,"
                                           "\"resetsAt\":\"2027-01-01T00:00:00Z\"}]", b) ==
                   ParseStatus::Invalid);
  TEST_ASSERT_TRUE(parseCurrentBudgetsJson("[{\"limitDollars\":50,\"spentDollars\":0,"
                                           "\"resetsAt\":\"nope\"}]", b) == ParseStatus::Invalid);
}

void test_parse_member_budgets_json() {
  Budget b;
  const char* ok =
      "[{\"user_id\":\"user_other\",\"limit_micro_cents\":\"1000000000\","
      "\"spent_micro_cents\":\"5\",\"resets_at\":\"2027-01-01T00:00:00Z\"},"
      "{\"user_id\":\"user_me\",\"limit_micro_cents\":\"5000000000\","
      "\"spent_micro_cents\":\"0\",\"exceeded\":false,\"resets_at\":\"2027-01-01T00:00:00.000Z\"}]";
  TEST_ASSERT_TRUE(parseMemberBudgetsJson(ok, "user_me", b) == ParseStatus::Ok);
  TEST_ASSERT_EQUAL_UINT64(5000000000ULL, b.limitMicroCents);
  TEST_ASSERT_EQUAL_UINT64(0, b.spentMicroCents);
  TEST_ASSERT_EQUAL_INT64(1798761600, b.resetsAt);

  const char* noLimit =
      "[{\"user_id\":\"user_me\",\"limit_micro_cents\":null,"
      "\"spent_micro_cents\":\"0\",\"resets_at\":\"2027-01-01T00:00:00Z\"}]";
  TEST_ASSERT_TRUE(parseMemberBudgetsJson(noLimit, "user_me", b) == ParseStatus::Unavailable);
  TEST_ASSERT_TRUE(parseMemberBudgetsJson(ok, "user_missing", b) == ParseStatus::Unavailable);

  const char* bad =
      "[{\"user_id\":\"user_me\",\"limit_micro_cents\":\"5x\","
      "\"spent_micro_cents\":\"0\",\"resets_at\":\"2027-01-01T00:00:00Z\"}]";
  TEST_ASSERT_TRUE(parseMemberBudgetsJson(bad, "user_me", b) == ParseStatus::Invalid);
  TEST_ASSERT_TRUE(parseMemberBudgetsJson("nope", "user_me", b) == ParseStatus::Invalid);
}

void test_json_parsers_with_large_unrelated_fields() {
  std::string noise;
  for (int i = 0; i < 300; ++i) {
    if (i > 0) noise += ",";
    noise += "{\"models\":[\"m1\",\"m2\"],\"note\":\"unrelated payload data that filters should drop\"}";
  }
  const std::string payload =
      "[{\"user_id\":\"user_other\",\"limit_micro_cents\":\"1\",\"noise\":[" + noise + "]},"
      "{\"user_id\":\"user_me\",\"limit_micro_cents\":\"5000000000\","
      "\"spent_micro_cents\":\"0\",\"resets_at\":\"2027-01-01T00:00:00Z\",\"noise\":[" + noise + "]}]";
  Budget b;
  TEST_ASSERT_TRUE(parseMemberBudgetsJson(payload.c_str(), "user_me", b) == ParseStatus::Ok);
  TEST_ASSERT_EQUAL_UINT64(5000000000ULL, b.limitMicroCents);
  TEST_ASSERT_EQUAL_INT64(1798761600, b.resetsAt);

  const std::string budgets =
      "[{\"limitDollars\":50,\"spentDollars\":0,\"coverage\":\"all\","
      "\"resetsAt\":\"2027-01-01T00:00:00Z\",\"noise\":[" + noise + "]}]";
  TEST_ASSERT_TRUE(parseCurrentBudgetsJson(budgets.c_str(), b) == ParseStatus::Ok);
  TEST_ASSERT_EQUAL_UINT64(5000000000ULL, b.limitMicroCents);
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
  TEST_ASSERT_TRUE(d.update(true, 3099) == TouchLogic::Event::None);
  TEST_ASSERT_TRUE(d.update(true, 10099) == TouchLogic::Event::None);
  TEST_ASSERT_TRUE(d.update(true, 10100) == TouchLogic::Event::OpenSetup);
  TEST_ASSERT_TRUE(d.update(true, 20000) == TouchLogic::Event::None);
  TEST_ASSERT_TRUE(d.update(false, 20100) == TouchLogic::Event::None);
  // A fresh hold after release needs another full 10 s.
  TEST_ASSERT_TRUE(d.update(true, 30000) == TouchLogic::Event::None);
  TEST_ASSERT_TRUE(d.update(true, 39999) == TouchLogic::Event::None);
  TEST_ASSERT_TRUE(d.update(true, 40000) == TouchLogic::Event::OpenSetup);

  TouchLogic e;
  e.update(true, 5000);
  int opens = 0;
  for (uint32_t t = 5010; t <= 16000; t += 10) {
    if (e.update(true, t) == TouchLogic::Event::OpenSetup) {
      ++opens;
    }
  }
  TEST_ASSERT_EQUAL_INT(1, opens);
}

void test_setup_form_merge_and_escape() {
  const SetupFormValues current("TestNet", "wifi-pass", "go-old", "console-old");
  SetupFormValues out;
  SetupFormValues submitted("TestNet", "", "", "");

  TEST_ASSERT_TRUE(mergeSetupForm(current, submitted, out) == SetupFormError::None);
  TEST_ASSERT_EQUAL_STRING("TestNet", out.ssid.c_str());
  TEST_ASSERT_EQUAL_STRING("wifi-pass", out.wifiPass.c_str());
  TEST_ASSERT_EQUAL_STRING("go-old", out.goKey.c_str());
  TEST_ASSERT_EQUAL_STRING("console-old", out.consoleKey.c_str());

  submitted = SetupFormValues("  NewNet  ", "", "  go-new  ", "  console-new  ");
  TEST_ASSERT_TRUE(mergeSetupForm(current, submitted, out) == SetupFormError::None);
  TEST_ASSERT_EQUAL_STRING("NewNet", out.ssid.c_str());
  TEST_ASSERT_EQUAL_STRING("", out.wifiPass.c_str());
  TEST_ASSERT_EQUAL_STRING("go-new", out.goKey.c_str());
  TEST_ASSERT_EQUAL_STRING("console-new", out.consoleKey.c_str());

  submitted = SetupFormValues("TestNet", " new pass ", "", "");
  TEST_ASSERT_TRUE(mergeSetupForm(current, submitted, out) == SetupFormError::None);
  TEST_ASSERT_EQUAL_STRING(" new pass ", out.wifiPass.c_str());

  TEST_ASSERT_TRUE(mergeSetupForm(current, SetupFormValues("", "", "", ""), out) ==
                   SetupFormError::SsidRequired);
  TEST_ASSERT_TRUE(mergeSetupForm(current, SetupFormValues(std::string(33, 'a'), "", "", ""), out) ==
                   SetupFormError::SsidTooLong);
  TEST_ASSERT_TRUE(mergeSetupForm(current, SetupFormValues("TestNet", std::string(65, 'p'), "", ""), out) ==
                   SetupFormError::PasswordTooLong);
  TEST_ASSERT_TRUE(mergeSetupForm(current, SetupFormValues("TestNet", "", std::string(257, 'k'), ""), out) ==
                   SetupFormError::KeyTooLong);
  TEST_ASSERT_TRUE(mergeSetupForm(current, SetupFormValues("TestNet", "", "bad\nkey", ""), out) ==
                   SetupFormError::ControlChar);

  const SetupFormValues noGo("TestNet", "", "", "console-only");
  TEST_ASSERT_TRUE(mergeSetupForm(noGo, SetupFormValues("TestNet", "", "", ""), out) ==
                   SetupFormError::MissingGoKey);
  const SetupFormValues noConsole("TestNet", "", "go-only", "");
  TEST_ASSERT_TRUE(mergeSetupForm(noConsole, SetupFormValues("TestNet", "", "", ""), out) ==
                   SetupFormError::MissingConsoleKey);
  TEST_ASSERT_TRUE(mergeSetupForm(SetupFormValues(), SetupFormValues("TestNet", "p", "g", "c"), out) ==
                   SetupFormError::None);

  TEST_ASSERT_EQUAL_STRING("a&amp;b&lt;c&gt;&quot;d&quot;&#39;e&#39;",
                           htmlEscape("a&b<c>\"d\"'e'").c_str());
}

void test_http_status_headers_and_chunks() {
  int status = 0;
  TEST_ASSERT_TRUE(parseHttpStatusLine("HTTP/1.1 200 OK", status));
  TEST_ASSERT_EQUAL_INT(200, status);
  TEST_ASSERT_TRUE(parseHttpStatusLine("HTTP/1.0 404", status));
  TEST_ASSERT_EQUAL_INT(404, status);
  TEST_ASSERT_FALSE(parseHttpStatusLine("HTTP/1.1 99 X", status));
  TEST_ASSERT_FALSE(parseHttpStatusLine("HTTP/2 200 OK", status));
  TEST_ASSERT_FALSE(parseHttpStatusLine("", status));

  HttpResponseMeta meta;
  TEST_ASSERT_TRUE(applyHttpHeaderLine("Content-Length: 123", meta));
  TEST_ASSERT_TRUE(meta.hasContentLength);
  TEST_ASSERT_EQUAL_UINT64(123, meta.contentLength);
  TEST_ASSERT_TRUE(applyHttpHeaderLine("Content-Length: 123", meta));
  TEST_ASSERT_FALSE(applyHttpHeaderLine("Content-Length: 124", meta));
  TEST_ASSERT_TRUE(applyHttpHeaderLine("Transfer-Encoding: gzip, Chunked", meta));
  TEST_ASSERT_TRUE(meta.chunked);
  TEST_ASSERT_TRUE(meta.hasContentLength);
  TEST_ASSERT_FALSE(applyHttpHeaderLine("BadHeader", meta));
  TEST_ASSERT_FALSE(applyHttpHeaderLine("Content-Length: -1", meta));

  HttpResponseMeta ignored;
  TEST_ASSERT_TRUE(applyHttpHeaderLine("X-Test: whatever", ignored));
  TEST_ASSERT_FALSE(ignored.hasContentLength);
  TEST_ASSERT_FALSE(ignored.chunked);

  uint64_t size = 0;
  TEST_ASSERT_TRUE(parseChunkSizeLine("1a", size));
  TEST_ASSERT_EQUAL_UINT64(26, size);
  TEST_ASSERT_TRUE(parseChunkSizeLine("A;foo=bar", size));
  TEST_ASSERT_EQUAL_UINT64(10, size);
  TEST_ASSERT_TRUE(parseChunkSizeLine("0", size));
  TEST_ASSERT_EQUAL_UINT64(0, size);
  TEST_ASSERT_TRUE(parseChunkSizeLine("0000000000000001", size));
  TEST_ASSERT_EQUAL_UINT64(1, size);
  TEST_ASSERT_FALSE(parseChunkSizeLine("", size));
  TEST_ASSERT_FALSE(parseChunkSizeLine("xyz", size));
  TEST_ASSERT_FALSE(parseChunkSizeLine("-1", size));
  TEST_ASSERT_FALSE(parseChunkSizeLine("10000000000000000", size));
}

void test_console_round_state() {
  const uint32_t base = 300000, retry = 300000, cap = 1800000;
  ConsoleRoundState s = nextConsoleRoundState(ConsoleRoundState(false, 0, base),
                                              ConsoleRoundKind::Auth, 401, base, retry, cap);
  TEST_ASSERT_TRUE(s.auth);
  TEST_ASSERT_EQUAL_INT(401, s.authCode);
  TEST_ASSERT_EQUAL_UINT32(retry, s.intervalMs);

  // A transient retry must not clear an existing auth failure.
  s = nextConsoleRoundState(s, ConsoleRoundKind::Transient, 0, base, retry, cap);
  TEST_ASSERT_TRUE(s.auth);
  TEST_ASSERT_EQUAL_INT(401, s.authCode);
  TEST_ASSERT_EQUAL_UINT32(retry, s.intervalMs);

  s = nextConsoleRoundState(s, ConsoleRoundKind::Auth, 403, base, retry, cap);
  TEST_ASSERT_TRUE(s.auth);
  TEST_ASSERT_EQUAL_INT(403, s.authCode);

  s = nextConsoleRoundState(s, ConsoleRoundKind::Clean, 0, base, retry, cap);
  TEST_ASSERT_FALSE(s.auth);
  TEST_ASSERT_EQUAL_INT(0, s.authCode);
  TEST_ASSERT_EQUAL_UINT32(base, s.intervalMs);

  ConsoleRoundState t = nextConsoleRoundState(ConsoleRoundState(false, 0, base),
                                              ConsoleRoundKind::Transient, 0, base, retry, cap);
  TEST_ASSERT_FALSE(t.auth);
  TEST_ASSERT_EQUAL_UINT32(600000, t.intervalMs);
  t = nextConsoleRoundState(ConsoleRoundState(false, 0, 600000), ConsoleRoundKind::Transient, 0, base, retry, cap);
  TEST_ASSERT_EQUAL_UINT32(1200000, t.intervalMs);
  t = nextConsoleRoundState(ConsoleRoundState(false, 0, 1200000), ConsoleRoundKind::Transient, 0, base, retry, cap);
  TEST_ASSERT_EQUAL_UINT32(1800000, t.intervalMs);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_iso8601_utc);
  RUN_TEST(test_utc_labels);
  RUN_TEST(test_scalar_formats);
  RUN_TEST(test_go_lines);
  RUN_TEST(test_budget_lines);
  RUN_TEST(test_lines_fit_edges);
  RUN_TEST(test_parse_go_usage_json);
  RUN_TEST(test_parse_usage_summary_json);
  RUN_TEST(test_parse_identity_json);
  RUN_TEST(test_parse_current_budgets_json);
  RUN_TEST(test_parse_member_budgets_json);
  RUN_TEST(test_json_parsers_with_large_unrelated_fields);
  RUN_TEST(test_touch_logic);
  RUN_TEST(test_setup_form_merge_and_escape);
  RUN_TEST(test_http_status_headers_and_chunks);
  RUN_TEST(test_console_round_state);
  return UNITY_END();
}
