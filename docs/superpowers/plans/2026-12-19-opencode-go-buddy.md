# OpenCode Go Buddy Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build a standalone ESP32-C3 desk display that shows OpenCode Go allowance meters on page 1 and the member's monthly Console budget plus month-to-date usage on page 2, toggled by a TTP223 touch sensor.

**Architecture:** A PlatformIO Arduino firmware on an ESP32-C3 SuperMini drives a 128×64 SSD1306 OLED and reads a TTP223 on GPIO 7. Pure logic (UTC handling, formatting/line fitting, streaming CSV aggregation, touch timing) lives in a host-testable library; hardware/network modules handle HTTPS, the setup portal, UI, and the app loop. The device calls OpenCode directly: Go usage, Console CSV usage export, and the member budget (internal endpoint first, public/deprecated member-budgets endpoint second).

**Tech Stack:** PlatformIO, Arduino C++ (ESP32-C3), Adafruit SSD1306 + Adafruit GFX, ArduinoJson 7, Unity native tests, PowerShell probe script.

**Spec:** `docs/superpowers/specs/2026-12-19-opencode-go-buddy-design.md`

## Global Constraints

- Hardware: ESP32-C3 SuperMini; 0.96" SSD1306 128×64 I²C OLED on SDA GPIO 8 / SCL GPIO 9, address `0x3C`; TTP223 signal on GPIO 7; both powered at 3.3 V. Optional LED omitted. 2.4 GHz Wi-Fi only.
- Display: stock 5×7 font = 21 columns; every rendered text line must be ≤ 21 characters. Monochrome only.
- All dates, month-to-date calculations, reset labels, and labels are UTC. Page 2 stats period is the current UTC calendar month.
- Standalone: no companion app. Keys live in NVS in plaintext; Console key must be a **personal** key with Custom permissions **Usage: Read** + **Spend limits: Read**. Never log, display, or echo keys after saving.
- HTTPS only with certificate verification (GTS Root R4 PEM from `https://pki.goog/repo/certs/gtsr4.pem`), valid NTP time, and redirects disabled. Never use `setInsecure()`.
- Touch: press < 1 s → toggle on release; 1 s to < 3 s → ignored; 3 s while held → setup portal. Page 1 on boot. 30 ms debounce.
- Polling: Go every 60 s; Console (identity if missing, stats, budget) every 300 s; immediate at boot and on UTC day rollover. Backoff doubles on transient errors, capped at 30 min. Countdowns tick locally every minute.
- Budget: never invent numbers. Use the working Console budget source; if neither works, show budget unavailable while still showing Cost/Requests/Tokens.
- Tokens = `input + output + cache_read + cache_write_5m + cache_write_1h`. Money uses integer microcents: `1 USD = 100,000,000 microcents`.
- Out of scope: PC bridge, OTA, battery, LED, animations, team views, budget editing, redistributing MakerWorld STLs.
- Repo starts empty; implementation happens on branch `feat/opencode-go-buddy`. Run all commands from the repository root. Commit after every task.
- If `pio` is missing, install with `py -m pip install platformio` (or the equivalent `python -m pip`).

## Review Focus

1. **UTC month boundaries, leap days, and rollover** — previous-month CSV rows must not count; countdowns must survive month/year boundaries; a 31-day month must work with the 90-day export. Pinned by Task 1 and Task 3 tests.
2. **21-column overflow on edge values** — 100% plus a 6-character countdown, `$500.00` budgets, sub-cent amounts (`<$0.01`), `now`, and large requests/tokens must still fit. Pinned by Task 2 line tests.
3. **Malformed or truncated CSV must not corrupt totals** — quoted commas, reordered headers, bad numbers, and mid-stream failures must not overwrite good data with partial zeros. Pinned by Task 3 tests and Task 5's "write output only after a complete stream" rule.
4. **Auth errors versus transient failures, per page** — 401/403 (including a non-personal Console key) replaces only the affected page with an auth-error screen; network/5xx/429/malformed data keeps cached values with a stale marker and never blanks the other page. Pinned by Task 5 status mapping and the Task 9 manual checklist.
5. **Secret handling** — keys are never echoed in portal HTML, never logged, blank portal fields keep existing secrets, and TLS refuses redirects so bearer tokens cannot be forwarded. Pinned by Task 4/6 implementation rules and Task 9 manual checks.

## File Map

| File | Responsibility |
|---|---|
| `platformio.ini`, `.gitignore` | Build envs (`esp32c3`, `native`) and ignores |
| `lib/gobuddy_core/library.json` | Pure-logic library manifest |
| `lib/gobuddy_core/src/gobuddy/model.h` | `GoMeter`, `GoUsage`, `MonthStats`, `Budget`, line constants |
| `lib/gobuddy_core/src/gobuddy/time_util.{h,cpp}` | ISO-8601 UTC parsing, UTC date labels, month start, day number |
| `lib/gobuddy_core/src/gobuddy/format.{h,cpp}` | Countdown/money/compact formatting, page line builders |
| `lib/gobuddy_core/src/gobuddy/csv_month.{h,cpp}` | Quote-aware, month-filtered streaming CSV aggregator |
| `lib/gobuddy_core/src/gobuddy/touch_logic.{h,cpp}` | Pure tap / ignore / hold state machine |
| `test/test_core/test_core.cpp` | Native Unity test suite for all core logic |
| `src/app_config.h`, `src/app_config.cpp` | `AppConfig` struct, `config_store` NVS load/save |
| `src/http_client.h`, `src/http_client.cpp`, `src/certs.h` | Verified HTTPS JSON GET and streamed-lines GET; root CA |
| `src/opencode_api.h`, `src/opencode_api.cpp` | Go usage, identity, CSV month stats, budget adapters |
| `src/setup_portal.h`, `src/setup_portal.cpp` | WPA2 setup AP + captive DNS + config form |
| `src/touch.h`, `src/touch.cpp` | GPIO 7 debounce feeding `TouchLogic` |
| `src/ui.h`, `src/ui.cpp` | Two pages, bars, auth/unavailable/message views, setup screen |
| `src/main.cpp` | Boot flow, Wi-Fi/NTP, polling/backoff, page state, touch handling |
| `tools/probe.ps1` | Local live-API probe (reads keys from env, never prints them) |
| `README.md` | BOM, wiring, case attribution, key setup, portal, behavior, verification, troubleshooting |

---

### Task 1: Scaffold PlatformIO and UTC core

**Files:**
- Create: `.gitignore`, `platformio.ini`, `lib/gobuddy_core/library.json`
- Create: `lib/gobuddy_core/src/gobuddy/model.h`, `lib/gobuddy_core/src/gobuddy/time_util.h`, `lib/gobuddy_core/src/gobuddy/time_util.cpp`
- Test: `test/test_core/test_core.cpp`

**Interfaces:**
- Produces: `gobuddy::GoMeter`, `GoUsage`, `MonthStats`, `Budget` (with `leftMicroCents()`), `kLineCols = 21`
- Produces: `bool parseIso8601Utc(const char*, int64_t&)`, `void epochToUtcDate(int64_t, int&, unsigned&, unsigned&)`, `void formatMonthStart(int64_t, char[11])`, `void formatMonthDay(int64_t, char*, size_t)`, `int64_t utcDayNumber(int64_t)`

- [ ] **Step 1: Initialize build files**

Create `.gitignore` (`.pio/`, `.vscode/`); `platformio.ini` with:
- `[env:esp32c3]`: `platform = espressif32`, `board = esp32-c3-devkitm-1`, `framework = arduino`, `monitor_speed = 115200`, flags `-DARDUINO_USB_MODE=1`, `-DARDUINO_USB_CDC_ON_BOOT=1`; `lib_deps = adafruit/Adafruit SSD1306`, `adafruit/Adafruit GFX Library`, `bblanchon/ArduinoJson@^7`.
- `[env:native]`: `platform = native`, `test_framework = unity`, `build_flags = -std=gnu++17`.

Create `lib/gobuddy_core/library.json` with `"name": "gobuddy_core"`, `"version": "0.1.0"`, `"build": { "srcDir": "src" }`.

- [ ] **Step 2: Write failing UTC tests**

```cpp
// test/test_core/test_core.cpp
#include <unity.h>
#include <gobuddy/time_util.h>
using namespace gobuddy;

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
  TEST_ASSERT_EQUAL_INT64(1, utcDayNumber(1797724799) - utcDayNumber(1797638400));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_iso8601_utc);
  RUN_TEST(test_utc_labels);
  return UNITY_END();
}
```

- [ ] **Step 3: Verify failure and implement**

Run `pio test -e native`; it fails to compile because declarations are missing. Implement `model.h` and `time_util.cpp` using civil-days-from-epoch arithmetic (no `timegm`/locale). `parseIso8601Utc` accepts `YYYY-MM-DDTHH:MM:SS`, optional `.digits`, and trailing `Z`; reject invalid dates/times and non-`Z` forms. Month abbreviations are `JAN FEB MAR APR MAY JUN JUL AUG SEP OCT NOV DEC`. `utcDayNumber(e) = e / 86400`.

- [ ] **Step 4: Re-run and commit**

Run `pio test -e native`; expect all tests PASS. Then:
```
git add .gitignore platformio.ini lib/gobuddy_core test/test_core
git commit -m "chore: scaffold PlatformIO and UTC helpers"
```

---

### Task 2: Formatting and screen line builders

**Files:**
- Create: `lib/gobuddy_core/src/gobuddy/format.h`, `lib/gobuddy_core/src/gobuddy/format.cpp`
- Modify: `test/test_core/test_core.cpp`

**Interfaces:**
- Produces: `std::string formatCountdown(int64_t remainingSec)`, `formatPercent(int percent)`, `formatMoney(uint64_t microCents)`, `formatCompact(uint64_t value)`
- Produces: `std::vector<std::string> goLines(const GoUsage&, int64_t nowEpoch)` (4 lines: header + 3 meters), `statsLines(const MonthStats&)` (2 lines), `budgetLines(const Budget&, const MonthStats&)` (5 lines: header, left, spent/reset, cost/requests, tokens)

- [ ] **Step 1: Add failing formatting tests**

Append tests asserting:
```cpp
formatCountdown(0) == "now"; formatCountdown(-5) == "now";
formatCountdown(30) == "<1m"; formatCountdown(60) == "1m";
formatCountdown(4*3600 + 49*60) == "4h49m";
formatCountdown(86400 + 12*3600) == "1d12h";
formatCountdown(20*86400 + 17*3600) == "20d17h";
formatPercent(0) == "0%"; formatPercent(100) == "100%";
formatMoney(0) == "$0.00"; formatMoney(1) == "<$0.01"; formatMoney(999999) == "<$0.01";
formatMoney(1000000) == "$0.01"; formatMoney(1234000000) == "$12.34";
formatMoney(5000000000ULL) == "$50.00"; formatMoney(123456000000ULL) == "$1235";
formatCompact(91) == "91"; formatCompact(1000) == "1K"; formatCompact(1250) == "1.3K";
formatCompact(5678901) == "5.7M"; formatCompact(999950) == "1M";
```
Also add `test_go_lines`, `test_budget_lines`, and `test_lines_fit_edges`; register them in `main`.

- [ ] **Step 2: Pin exact line output**

With `now = 1797681600` and resets at `now + 4h49m`, `now + 1d12h`, `now + 20d17h`, meter values `0`, `2`, `1`, assert `goLines` returns exactly:
```
GO        RENEW JAN 9
5-HOUR   0%  in 4h49m
WEEKLY   2%  in 1d12h
MONTHLY  1% in 20d17h
```
With budget `{true, 5000000000, 0, 1798761600}` and stats `{1234000000, 4321, 5678901}`, assert `budgetLines` returns:
```
MONTHLY BUDGET $50.00
LEFT $50.00/$50.00
SPENT $0.00 RST JAN 1
COST $12.34  REQ 4321
TOKENS 5.7M
```
Edge assertions (all lines must have `size() <= 21`):
- Monthly meter `{100, true, now + 20d17h}` → line equals `"MONTHLY 100%   20d17h"` (no `in `).
- Budget limit `$500.00`, spent `$250.00` → line 0 `"MONTHLY BUDGET $500"`, line 2 `"SPENT $250 RST JAN 1"`.
- Cost `0`, requests `0`, tokens `0`; cost 1 microcent; requests 1250; tokens 999950; exhausted countdown (`resetsAt <= now`) → every line ≤ 21 and no trailing spaces beyond column 21.

- [ ] **Step 3: Verify failure, implement, verify pass**

Run `pio test -e native`; expect link/compile failure for missing functions. Implement `format.cpp`:
- Meter row (percent 0–99): label padded to 7, one space, percent right-aligned in 3, one space, countdown right-aligned in 9 with prefix `in ` (`now` is right-aligned without `in`). For percent 100: label 7, one space, percent width 4, one space, countdown right-aligned in 8 without `in `.
- Header: `"GO"` + spaces + `"RENEW " + formatMonthDay(usage.monthly.resetsAt)` = 21 chars.
- `statsLines`: `"COST " + money + "  REQ " + compact(requests)` (collapse to one space before `REQ` if needed), `"TOKENS " + compact(tokens)`.
- `budgetLines`: compose `MONTHLY BUDGET`, `LEFT …/…`, `SPENT … RST <date>`, then `statsLines`. If a composed line exceeds 21, retry money values with whole dollars (no cents), then compact K/M; for the spent line, drop the `RST ` prefix only if still too long. `left = budget.leftMicroCents()`. Reset date = `formatMonthDay(budget.resetsAt)`.
- `formatMoney`: zero → `$0.00`; positive < one cent → `<$0.01`; below $1,000 → `$X.XX` with half-up cent rounding; at or above $1,000 → `$<whole dollars>` rounded half-up. `formatCompact`: values < 1,000 plain; otherwise half-up to one decimal in K/M/B/T, trim `.0`, promote at `999.95K`-style rollover.

Run `pio test -e native`; expect PASS. Commit:
```
git add lib/gobuddy_core/src/gobuddy/format.h lib/gobuddy_core/src/gobuddy/format.cpp test/test_core/test_core.cpp
git commit -m "feat: format and line-fit both display pages"
```

---

### Task 3: Streaming CSV month aggregator

**Files:**
- Create: `lib/gobuddy_core/src/gobuddy/csv_month.h`, `lib/gobuddy_core/src/gobuddy/csv_month.cpp`
- Modify: `test/test_core/test_core.cpp`

**Interfaces:**
- Produces: `class CsvMonthAggregator` with `bool begin(const std::string& monthStart, const std::string& userId)`, `bool addLine(const std::string& line)`, `bool headerOk() const`, `MonthStats stats() const`

- [ ] **Step 1: Add failing CSV tests**

Required header columns: `day, requests, input_tokens, output_tokens, cache_read_tokens, cache_write_5m_tokens, cache_write_1h_tokens, cost_micro_cents`; `user_id` is optional. Add tests:
- Full reordered header with quoted commas in `user_name`: `begin("2026-12-01", "user_me")` returns true.
- Row `2026-12-19,member,user_me,"Test User",opencode-go,glm,10,100,20,30,4,5,1234000000` → included.
- Row `2026-12-01,member,user_me,x,opencode-go,glm,1,1,1,1,1,1,1000000` → included.
- Row with `2026-11-30` → ignored; row with `user_other` → ignored.
- Row `2026-12-02,member,user_me,x,opencode-go,glm,bad,1,1,1,1,1,1` → returns false and changes nothing.
- A valid row after the bad one is still included.
- Final totals: requests `11`, tokens `164`, costMicroCents `7000000`.
- Empty month (header only) → zeros. Missing required column → `begin` returns false.

- [ ] **Step 2: Verify failure, implement, verify pass**

Run `pio test -e native`; expect failure. Implement a quote-aware CSV field splitter and header-name-to-index map. `addLine`: split fields; malformed/negative/non-numeric → return false; if `user_id` column exists and differs from `userId` → ignore; if `day < monthStart` → ignore; otherwise add `requests`, `cost_micro_cents`, and the five token columns. Empty lines are ignored (return true). Header state must be established by `begin`.

Run `pio test -e native`; expect PASS. Commit:
```
git add lib/gobuddy_core/src/gobuddy/csv_month.h lib/gobuddy_core/src/gobuddy/csv_month.cpp test/test_core/test_core.cpp
git commit -m "feat: aggregate month-to-date usage from export CSV"
```

---

### Task 4: Verified HTTPS transport

**Files:**
- Create: `src/http_client.h`, `src/http_client.cpp`, `src/certs.h`

**Interfaces:**
- Produces: `struct HttpResult { bool transportOk; int status; std::string body; }`
- Produces: `HttpResult httpsGetJson(const std::string& url, const std::string& bearer, const std::string& orgId = "", size_t maxBodyBytes = 32768)`
- Produces: `using LineCallback = void (*)(void* ctx, const char* line, size_t len)` and `int httpsGetLines(const std::string& url, const std::string& bearer, LineCallback cb, void* ctx)`

- [ ] **Step 1: Add root CA and transport**

Download `https://pki.goog/repo/certs/gtsr4.pem` and embed it as `constexpr char kGtsRootR4Pem[]` in `src/certs.h` (raw string literal). Confirm the live chain still ends at GTS Root R4 with:
```
node -e "const t=require('tls');const s=t.connect(443,'opencode.ai',()=>{let c=s.getPeerCertificate(true),i=0;while(c&&i<5){console.log(i++,c.subject?.CN,'<-',c.issuer?.CN);if(c.issuerCertificate===c)break;c=c.issuerCertificate}s.end()})"
```
Implement both functions with a per-request `WiFiClientSecure` + `HTTPClient`: `setCACert(kGtsRootR4Pem)`, timeouts 15 s, `setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS)`, headers `Authorization: Bearer …`, `Accept: application/json` or `text/csv`, plus `x-org-id` when `orgId` is non-empty. Fail before connecting if `time(nullptr) < 1700000000`.

`httpsGetJson` returns `transportOk=false` on transport/TLS/timeout/oversize failure; non-2xx responses still return `transportOk=true` with status and body (body may be empty).

`httpsGetLines` uses a `LineSink : public Stream` with a 512-byte line buffer, strips trailing `\r`, emits a callback per line including the header, flushes a final unterminated line, and feeds the sink through `http.writeToStream(&sink)` so chunked encoding is decoded. Non-200 responses return their status without streaming the body. Transport errors, timeouts, or overlong lines return a negative value. Never log headers, URLs with secrets, or bodies.

- [ ] **Step 2: Build and commit**

Run `pio run -e esp32c3`; expect SUCCESS. Commit:
```
git add src/http_client.h src/http_client.cpp src/certs.h
git commit -m "feat: add verified HTTPS transport with streamed lines"
```

---

### Task 5: OpenCode data adapters and local probe

**Files:**
- Create: `src/app_config.h` (struct only), `src/opencode_api.h`, `src/opencode_api.cpp`, `tools/probe.ps1`

**Interfaces:**
- Produces: `struct AppConfig { std::string ssid, wifiPass, goKey, consoleKey; bool complete() const; }`
- Produces: `enum class ApiStatus { Ok, Auth, Unavailable, Transient }`, `struct ApiResult { ApiStatus status; int code; }`
- Produces: `ApiResult fetchGoUsage(const AppConfig&, gobuddy::GoUsage&)`, `fetchIdentity(const AppConfig&, std::string& userId, std::string& workspaceId)`, `fetchMonthStats(const AppConfig&, const std::string& userId, const std::string& monthStart, gobuddy::MonthStats&)`, `fetchBudget(const AppConfig&, const std::string& workspaceId, const std::string& userId, gobuddy::Budget&)`

- [ ] **Step 1: Implement the four adapters**

- `fetchGoUsage`: GET `https://opencode.ai/inference/go/v1/usage` with the Go key. Parse `usage.rolling/weekly/monthly`; each needs numeric `percent` and parseable `resetsAt`. `status == "rate-limited"` → `limited = true`, `percent = 100`; otherwise `limited = false`, percent clamped to 0..100. Any missing window/invalid ISO → `Transient` (bad response), output untouched.
- `fetchIdentity`: GET `https://opencode.ai/console/api/v2/me`. Require `credential.kind == "personal_key"`; non-personal → `Auth` with `code = 0`. Extract `credential.user.id` and `workspace.id`.
- `fetchMonthStats`: GET `https://opencode.ai/console/api/v2/usage/export?range=90d&user_id=<urlencoded id>` with Console key. Stream lines through `CsvMonthAggregator(monthStart, userId)`. Only assign `out = agg.stats()` after HTTP 200, complete stream, and valid header; any failure leaves `out` untouched.
- `fetchBudget`: try `GET https://opencode.ai/console/api/policies/current-budgets` with the Console key and `x-org-id: workspaceId`, JSON filtered to needed fields. A valid non-empty array → convert dollar numbers to microcents (`llround(v * 1e8)`), read ISO `resetsAt`; prefer entries with `coverage == "all"` and pick lowest remaining, else lowest remaining overall. If this attempt returns 403/404 or an empty valid array → try `GET https://opencode.ai/console/api/v2/budgets/members`; find `user_id == userId`, parse decimal-string `limit_micro_cents`/`spent_micro_cents` and ISO `resets_at`; null/absent limit → `Unavailable`. 401 on either endpoint → `Auth`. 403/404 from both → `Unavailable`. Other failures/parse errors → `Transient` (for the current source).
- Map all other non-200 HTTP statuses: 401/403 → `Auth`, everything else → `Transient`. Apply ArduinoJson filters so large member arrays are not retained. Use `result.code` for the HTTP status (0 only for non-personal key).

- [ ] **Step 2: Write `tools/probe.ps1`**

PowerShell script reading `$env:GO_KEY` and `$env:CONSOLE_KEY`; exits with a clear message if missing; never prints either key. It performs and prints non-secret results for:
1. Go usage: status + rolling/weekly/monthly `status/percent/resetsAt`.
2. `/api/v2/me`: HTTP status, `credential.kind`, `workspace.id`, `credential.user.id`, `scopes`.
3. 90-day usage export with `user_id`: parse CSV, aggregate current UTC month (`day >= yyyy-MM-01`) and print requests, total tokens (five token columns), cost USD (`cost_micro_cents / 1e8`), plus previous-month totals for sanity.
4. `https://opencode.ai/console/api/policies/current-budgets` with `Authorization` + `x-org-id`: print status or each budget's `limitDollars`, `spentDollars`, `resetsAt`, `coverage`, `per`.
5. `https://opencode.ai/console/api/v2/budgets/members`: print status and the caller's `user_id` entry (`limit_micro_cents`, `spent_micro_cents`, `resets_at`), or nothing if not found.
Use `-UseBasicParsing` on Windows PowerShell 5.1 and TLS 1.2.

- [ ] **Step 3: Build and commit**

Run `pio run -e esp32c3`; expect SUCCESS. Do not run the probe with real keys inside an automated agent; the user runs it locally. Commit:
```
git add src/app_config.h src/opencode_api.h src/opencode_api.cpp tools/probe.ps1
git commit -m "feat: add OpenCode usage, identity, CSV and budget adapters"
```

---

### Task 6: Config storage, setup portal, and touch

**Files:**
- Modify: `src/app_config.h`; create `src/app_config.cpp`
- Create: `src/setup_portal.h`, `src/setup_portal.cpp`, `src/touch.h`, `src/touch.cpp`
- Create: `lib/gobuddy_core/src/gobuddy/touch_logic.h`, `lib/gobuddy_core/src/gobuddy/touch_logic.cpp`
- Modify: `test/test_core/test_core.cpp`

**Interfaces:**
- Produces: `namespace config_store { AppConfig load(); bool save(const AppConfig&); }`
- Produces: `constexpr char kSetupApSsid[] = "GoBuddy-Setup"; constexpr char kSetupApPassword[] = "gobuddy-setup"; void runSetupPortal(const AppConfig& current);`
- Produces: `class TouchLogic { public: enum class Event { None, Tap, OpenSetup }; Event update(bool pressed, uint32_t nowMs); };`
- Produces: `void touchBegin(); TouchLogic::Event touchPoll(uint32_t nowMs);`

- [ ] **Step 1: Add failing touch tests**

Fresh `TouchLogic` per case:
- pressed at 100, released at 1099 → `Tap`.
- pressed at 100, released at 1100 → `None` (exactly 1000 ms ignored).
- pressed at 100, held at 3099 → `None`; at 3100 → `OpenSetup`; at 4000 → `None`; released at 4100 → `None`.
- Press held from 5000: repeated `update(true, …)` emits `OpenSetup` only once.
Register in `main`.

- [ ] **Step 2: Verify failure and implement `TouchLogic`**

Run `pio test -e native`; expect failure. Implement the state machine in `touch_logic.cpp` using `uint32_t` subtraction. In `src/touch.cpp`, configure GPIO 7 as `INPUT_PULLDOWN`, debounce raw readings with a 30 ms stable interval, and feed `TouchLogic::update(debouncedPressed, nowMs)`.

- [ ] **Step 3: Implement config store and portal**

- `app_config.cpp`: `Preferences` namespace `"gobuddy"`, keys `ssid`, `wpass`, `gokey`, `ckey`; `load()` reads all; `save()` writes all and returns success. `AppConfig::complete()` = non-empty `ssid`, `goKey`, `consoleKey` (empty Wi-Fi password allowed).
- `setup_portal.cpp`: disconnect station Wi-Fi, `WiFi.mode(WIFI_AP)`, `softAP(kSetupApSsid, kSetupApPassword)`, start `DNSServer` on port 53 (`"*"` → AP IP) and `WebServer` on 80. `GET /` serves a minimal inline form with fields `ssid`, `wpass`, `gokey`, `ckey`:
  - SSID prefilled HTML-escaped; password and key inputs blank with placeholders saying blank keeps the current value; key fields are `type="password"`, `autocomplete="off"`; never render an existing key or Wi-Fi password.
  - `POST /save`: read fields. `ssid` trimmed, 1–32 chars, required. If `wpass` is non-empty use it; if blank and SSID unchanged keep current password; if blank and SSID changed store empty password (open network). Keys trimmed, max 256 chars, no control characters; non-empty replaces, blank keeps current; final resulting Go and Console keys must be non-empty, else respond HTTP 400 with a short error page. Save via `config_store::save`; respond "Saved, rebooting" and mark done. Loop `dns.processNextRequest(); server.handleClient(); delay(2);` until saved or 300 s timeout, then return; caller restarts. Reject oversized form values.
- Note: portal intentionally has no CSRF token because it runs only on the isolated WPA2 AP.

- [ ] **Step 4: Run tests and build, commit**

Run `pio test -e native` (expect PASS) and `pio run -e esp32c3` (expect SUCCESS). Commit:
```
git add src/app_config.h src/app_config.cpp src/setup_portal.h src/setup_portal.cpp src/touch.h src/touch.cpp lib/gobuddy_core/src/gobuddy/touch_logic.h lib/gobuddy_core/src/gobuddy/touch_logic.cpp test/test_core/test_core.cpp
git commit -m "feat: add NVS config, setup portal and touch timing"
```

---

### Task 7: OLED UI

**Files:**
- Create: `src/ui.h`, `src/ui.cpp`

**Interfaces:**
- Produces: `enum class PageViewKind { Data, AuthError, Unavailable, Message };`
- Produces:
```cpp
struct GoView {
  PageViewKind kind = PageViewKind::Message;
  gobuddy::GoUsage usage{};
  int64_t nowEpoch = 0;
  bool stale = false;
  int authCode = 0;
  const char* message = "";
};
struct BudgetView {
  PageViewKind kind = PageViewKind::Message;
  gobuddy::Budget budget{};
  gobuddy::MonthStats stats{};
  bool stale = false;
  int authCode = 0;
  const char* message = "";
};
bool uiBegin();
void uiRenderGo(const GoView& view);
void uiRenderBudget(const BudgetView& view);
void uiShowSetup();
```

- [ ] **Step 1: Implement display drawing**

- `uiBegin`: `Wire.begin(8, 9); Wire.setClock(400000);` init `Adafruit_SSD1306(128, 64, &Wire, -1)` with `SSD1306_SWITCHCAPVCC` at `0x3C`; clear and return the init result.
- Font: stock Adafruit 5×7 (6 px advance, 8 px rows); text at `x = 1`.
- `Data` on `uiRenderGo`: 4 lines from `goLines` at `y = 0, 10, 27, 44`; 124×6 px bars at `x = 2`, `y = 19, 36, 53`, fractions `percent/100` for rolling/weekly/monthly (use the resolved display percent: limited → 100).
- `Data` on `uiRenderBudget`: 5 lines from `budgetLines` at `y = 0, 9, 26, 35, 44`; 124×6 px bar at `x = 2, y = 18`, fraction `limit ? min(1.0, spent/limit) : 1.0`; `Unavailable` view: lines `"MONTHLY BUDGET N/A"`, `"BUDGET UNAVAILABLE"`, empty outlined bar, `statsLines(stats)` at `y = 35, 44`.
- Bar (`drawBar(x, y, w, h, fraction)`): 1 px rounded outline radius 2; inner fill from `x+2` to `x+2+round(fraction*(w-4))`, height `h-4`; if `fraction > 0` and rounded width is 0, fill 1 px; `fraction == 0` leaves the outline empty.
- Stale marker: 3×3 filled square at `(124, 60)` whenever `view.stale` on a `Data` or `Unavailable` view.
- `AuthError`: centered 3 lines: title `"GO KEY ERROR"` or `"CONSOLE KEY ERROR"`, detail (`"HTTP <code>"` if `code > 0`, `"USE GO KEY"` for Go code 0, `"USE PERSONAL KEY"` for Console code 0), then `"HOLD 3S TO SET UP"`. Keep each ≤ 21 chars.
- `Message`: split `view.message` on `\n` (at most 3 lines, each ≤ 21 chars as supplied by caller); center each line vertically; empty text renders nothing.
- `uiShowSetup`: draw 4 lines centered: `"GoBuddy Setup"`, `"WiFi: GoBuddy-Setup"`, `"Pass: gobuddy-setup"`, `"192.168.4.1"`.
- Every render clears the buffer, draws, then calls `display.display()`.

- [ ] **Step 2: Build and commit**

Run `pio run -e esp32c3`; expect SUCCESS (temporary unused-function warnings are fine). Commit:
```
git add src/ui.h src/ui.cpp
git commit -m "feat: render both OLED pages and status views"
```

---

### Task 8: Main application loop

**Files:**
- Create: `src/main.cpp`

**Interfaces:**
- Consumes all modules from Tasks 1–7. No new public interfaces.

- [ ] **Step 1: Implement boot flow**

- `setup()`: `Serial.begin(115200)`; `uiBegin()`; `touchBegin()`; `config_store::load()`.
- If config incomplete: `uiShowSetup(); runSetupPortal(cfg); ESP.restart();`.
- Otherwise: show `"CONNECTING WIFI..."`; connect with `WiFi.mode(WIFI_STA)`, `WiFi.setAutoReconnect(true)`, `WiFi.begin(ssid, pass)`; wait up to 20 s. On failure, show `"WIFI FAILED\nHOLD 3S TO SET UP\nRETRYING..."` and continue into `loop()` (no infinite block). On success, call `configTime(0, 0, "pool.ntp.org", "time.google.com")` and wait up to 15 s for `time(nullptr) >= 1700000000`; if time is not ready, show `"SYNCING TIME..."` and continue.
- From the first loop onward, a `TouchLogic::Event::OpenSetup` anywhere (including waiting states) runs `uiShowSetup(); runSetupPortal(cfg); ESP.restart();`.

- [ ] **Step 2: Implement state and polling**

Maintain: page (`Go` default), config, `userId`/`workspaceId` (persist in RAM once fetched), `GoUsage` + `haveGo` + Go auth flag/code + Go stale flag, `MonthStats` + `haveStats` + stats transient flag, budget state (`Unknown`, `Available`, `Unavailable`) + budget value + transient flag, Console auth flag/code. Poll timers: Go 60 s, Console 300 s; backoff constants: Go base 60 s, Console base 300 s, cap 1,800 s; auth failures retry no faster than 300 s.

Each `loop()` iteration:
1. `ev = touchPoll(millis())`. On `Tap`, flip the page and mark dirty. On `OpenSetup`, run setup as above.
2. If Wi-Fi is down: mark stale on pages with data; retry `WiFi.begin(cfg.ssid, cfg.wifiPass)` every 30 s. Do not call HTTPS until connected and `time(nullptr) >= 1700000000`.
3. When due, run **Go fetch**: call `fetchGoUsage`.
   - `Ok`: store usage, clear auth, clear stale, restore 60 s interval.
   - `Auth`: set Go auth + code (auth view overrides cached values), do not clear `haveGo`, set retry 300 s.
   - `Transient`: if `haveGo`, keep data and set Go stale; otherwise show `Message` `"NO GO DATA YET\nRETRYING..."`; double interval capped at 30 min.
4. When due, run **Console poll**:
   - If `userId` empty, call `fetchIdentity`; `Auth` → page 2 auth view (code; 0 = personal key required); `Transient` → keep previous Console state, mark transient/stale, back off; `Ok` → save IDs.
   - Fetch stats with `monthStart = formatMonthStart(now)`; `fetchMonthStats(cfg, userId, monthStart, tmp)` then assign on `Ok`. `Auth` → Console auth. `Transient` → keep previous stats, flag transient.
   - Fetch budget with `fetchBudget(cfg, workspaceId, userId, tmp)`; `Ok` → `Available`; `Unavailable` → `Unavailable`; `Auth` → Console auth; `Transient` → keep previous budget state and value, flag transient.
   - Derive page 2 view: Console auth → `AuthError`; else if no stats yet and transient → `Message` `"CONSOLE DATA\nUNAVAILABLE"`; else if no stats yet → `Message` `"FETCHING DATA..."`; else if budget `Available` → `Data` with `stale = statsTransient || budgetTransient`; else → `Unavailable` with stats and `stale = statsTransient || budgetTransient` (this covers `Unavailable` and never-fetched budget).
   - Successful poll resets the Console interval to 300 s and clears its transient flag; transient failure doubles interval up to 30 min.
5. Detect UTC day change (`utcDayNumber(now) != lastDay`): force both polls due immediately; keep existing values until replaced.
6. Refresh NTP every 6 h by calling `configTime` again when Wi-Fi is up.
7. Render when dirty or when the UTC minute changes (for countdowns): `uiRenderGo` / `uiRenderBudget` with the current views. Do not fetch from inside render.
8. Serial logs: status and HTTP codes only; never keys, SSIDs, or passwords (`# ponytail:` comment on the short blocking requests: a tap during an HTTPS call may be missed; upgrade to interrupt-captured touch if it bites).

- [ ] **Step 3: Build and commit**

Run `pio test -e native` (expect PASS) and `pio run -e esp32c3` (expect SUCCESS; fix warnings that indicate real mistakes). Commit:
```
git add src/main.cpp
git commit -m "feat: wire polling, state handling and touch into firmware"
```

---

### Task 9: Bring-up probe, README, and verification

**Files:**
- Modify: `src/opencode_api.cpp` only if live probe results require an adapter change
- Create: `README.md`

- [ ] **Step 1: Run the local live probe with the user**

Ask the user to run locally (keys set only in their shell, never pasted into chat):
```
$env:GO_KEY="..."; $env:CONSOLE_KEY="..."
powershell -NoProfile -ExecutionPolicy Bypass -File tools\probe.ps1
```
Confirm from the non-secret output:
- `/api/v2/me` returns `personal_key`, a `workspace.id`, and a `user.id`.
- One budget source returns the member's monthly budget: limit `50`, spent `0`, reset on the 1st UTC (or the actual current values). Record which source worked.
- Current-month export totals match Console Activity: Cost `$12.34`, Requests `4321`, Tokens `5.7M` (or the actual current values). If Tokens differs, adjust the token-column sum in `csv_month.cpp` and its Task 3 test to match Console, then re-run tests.
- If neither budget endpoint returns a budget, keep the `Unavailable` behavior and report that to the user; do not hardcode `$50`.

- [ ] **Step 2: Write README**

Include: project summary; BOM (ESP32-C3 SuperMini, 0.96" SSD1306 I2C, TTP223, wires, USB-C); wiring table (OLED SDA 8, SCL 9, VCC 3.3V, GND; TTP223 I/O 7, VCC 3.3V, GND) and TTP223 momentary-mode note; note that some SuperMini boards have an LED on GPIO 8 that may glow during I2C; case link [MakerWorld 0.96" design](https://makerworld.com/en/models/2051935) (v3 profile with TTP223 slot, MakerWorld license, STLs not bundled); key creation steps (Go key; Console personal API key, Custom permissions Usage: Read + Spend limits: Read, never Full access); build/flash commands (`pio test -e native`, `pio run -e esp32c3`, upload); setup portal steps and hold gesture; the two page layouts and data definitions; UTC note; 90-day export every 5 min; plaintext NVS and key-rotation note; error/stale states; probe usage; troubleshooting table (401/403, non-personal key, Wi-Fi 2.4 GHz, stale marker, budget unavailable).

- [ ] **Step 3: Run automated checks**

Run:
```
pio test -e native
pio run -e esp32c3
```
Expect all native tests PASS and firmware SUCCESS.

- [ ] **Step 4: Hardware verification checklist (user, on the physical device)**

Record pass/fail for each:
1. Erase + flash fresh; OLED shows setup AP `GoBuddy-Setup` / password `gobuddy-setup` / `192.168.4.1`; blank key form is rejected; valid save reboots into Wi-Fi join.
2. Page 1 appears by default and matches the Go usage endpoint (`/usage` or Console Go page) for all three windows.
3. Quick tap flips to page 2 and back; page 2 shows the Console budget (`$50.00` / left / spent / reset) and month-to-date Cost/Requests/Tokens consistent with Console.
4. Countdowns tick once a minute; bars reflect percentages and spent fraction.
5. Hold 3 s opens setup without toggling on release; a 1.5 s hold does nothing; saving with blank key fields preserves existing keys.
6. A deliberately invalid Console key shows `CONSOLE KEY ERROR` on page 2 while page 1 still works; a service-account Console key shows the personal-key message; restoring the key recovers after reboot.
7. Disconnecting Wi-Fi or using a bad Go key shows the stale marker (after cached data) or auth error for the affected page only; restoring recovers.
8. Serial output contains no API keys.

If no physical device is available in the build environment, report these as "awaiting hardware verification" rather than passing them.

- [ ] **Step 5: Commit**

```
git add README.md src lib test tools
git commit -m "docs: add wiring, setup and verification guide"
```

---

## Plan self-review notes

- Every approved design element maps to a task: hardware/wiring and case notes → README (Task 9); both layouts and line fitting → Tasks 2 and 7; UTC/time → Tasks 1, 2, 8; CSV export → Tasks 3 and 5; budget adapters and probe → Tasks 5 and 9; auth/stale behavior → Tasks 5, 8 and 9; setup portal/NVS/touch → Task 6; TLS/secret handling → Tasks 4 and 6.
- The budget endpoints stay intentionally probe-dependent: both adapters and the honest `Unavailable` view are built, and Task 9 decides precedence from live results.
- Hardware-only checks are explicitly user-run; automated checks stop at native tests and the ESP32-C3 build.
