# OpenCode Go Buddy

A standalone ESP32-C3 desk display for a single OpenCode Go subscriber.

- **Page 1** shows the Go 5-hour, weekly and monthly allowance meters with percent used, reset countdowns and bars.
- **Page 2** shows current Go billing-period usage: UTC period dates plus **Cost**, exact **Requests**, and **Tokens**.
- **Page 3 (API key %)** shows the share of current-period usage by API key, five keys per page.
- A quick tap on the TTP223 touch sensor cycles Page 1 → 2 → API key % → 1. On the API key % screen, taps advance through further key pages before returning to Page 1.
- No companion app: the ESP32 talks to OpenCode over HTTPS.

| Page 1 (default) | Page 2 | Page 3 |
|---|---|---|
| `5-hour   0%     4h49m` + bar | `Period  DEC 9 - JAN 9` | `Dev Laptop 50%  $5.00` |
| `Weekly   2%     1d12h` + bar | `Cost           $12.34` | `QA Runner  30%  $3.00` |
| `Monthly  1%    20d17h` + bar | `Requests         4321` | `Tablet     15%  $1.50` |
|  | `Tokens           5.7M` | `ops: ci ag  1%  $0.50` |

The OLED is 128×64 monochrome with a 5×7 pixel font (21 columns), so the pages are compact adaptations of the wider Console screenshots.

## Hardware

Based on Keralots' **3€ Super simple PC monitoring/clock OLED 0.96"** design:

- Case: [MakerWorld model 2051935](https://makerworld.com/en/models/2051935) — use the v3 print profile for the 0.96" OLED with the optional TTP223 space.
- Reference firmware and assembly notes: [Keralots/SmallOLED-PCMonitor](https://github.com/Keralots/SmallOLED-PCMonitor).
- The MakerWorld model has its own license; its STL files are not bundled here. Pick the case profile matching your OLED PCB variant.

### Bill of materials

| Part | Notes |
|---|---|
| ESP32-C3 SuperMini | 4 MB flash, 2.4 GHz Wi-Fi only |
| 0.96" SSD1306 OLED | 128×64, I²C, address `0x3C` |
| TTP223 capacitive touch module | Default momentary mode, active-high |
| Jumper wires / solder | 4 wires for OLED, 3 for touch |
| USB-C cable + 5 V supply | Powers the board; no battery |
| Printed case | MakerWorld v3 profile linked above |

### Wiring

| Signal | ESP32-C3 SuperMini |
|---|---|
| OLED SDA | GPIO 8 |
| OLED SCL | GPIO 9 |
| OLED VCC | 3.3 V |
| OLED GND | GND |
| TTP223 I/O | GPIO 7 |
| TTP223 VCC | 3.3 V |
| TTP223 GND | GND |

Notes:

- Leave the TTP223 mode jumpers at their default (momentary, active-high). In toggle mode the output latches and tap/hold will not work.
- Some ESP32-C3 SuperMini boards have a built-in LED tied to GPIO 8; it may glow faintly during I²C traffic. This is cosmetic.
- The optional filament/LED feature of the reference project is not used.
- Use a 2.4 GHz Wi-Fi network; the ESP32-C3 has no 5 GHz radio.

## Keys you need

Go Buddy uses two separate **personal** API keys, both created in the same Console workspace. Keep them separate: the Go key cannot call models, and the Console key can only read usage data, not run inference.

| Key | Used for | Permissions |
|---|---|---|
| **Go API key** | Page 1 (`GET /inference/go/v1/usage`) | **Models: Read** only |
| **Console API key** | Page 2 (identity, usage summary) | **Usage: Read** only |

Permission labels in the Console have changed over time: **Restricted** was previously called **Custom**. Match by resource and level. Use personal keys for both. Page 2 specifically requires a personal Console key because the usage belongs to you as a member; service-account keys are rejected there.

### 1. Create the Go API key

1. Sign in at [opencode.ai/console](https://opencode.ai/console) and select the workspace with your active **Go** or **Go Plus** subscription. (On Go Teams, any member's personal key in that workspace works.)
2. Open the account menu (top-right) → **Account** → **Personal API keys** → **Add API key**. Some UI versions label the menu item **API keys**; owners and admins may also use **API › API keys** in the sidebar.
3. Set:
   - **Workspace:** the workspace with the Go subscription.
   - **Key name:** for example `Go Buddy - Go usage`.
   - **Expiration:** a bounded lifetime you are comfortable with (for example 90 or 180 days). When it expires, page 1 shows a key error; create a new key and re-enter it through the setup portal.
   - **Permissions:** **Restricted** (older label: **Custom**), with **Models: Read** and **every other resource set to None** (Usage, Spend limits/Budgets, Members, Providers, Billing, Workspace settings, SSO, Service accounts, API keys).
4. Do not use the **Models only**, **All**/**Full access**, or **Read only** presets: those allow model calls or read every resource. Do not grant **Models: Request** unless the check below shows `Read` is insufficient.
5. Click **Create**/**Add API key**. The full key (`oc_sk_...`) is shown only once; copy it to a password manager. Never put it in chat, a screenshot, or source control.
6. Verify it locally before entering it on the device:

   ```powershell
   $env:GO_KEY = "oc_sk_..."
   curl.exe -sS -i https://opencode.ai/inference/go/v1/usage `
     -H "Authorization: Bearer $env:GO_KEY" `
     -H "Accept: application/json"
   Remove-Item Env:GO_KEY
   ```

   Expected: **HTTP 200** with `usage.rolling`, `usage.weekly` and `usage.monthly` objects.
   - **401:** missing, invalid, revoked or expired key.
   - **403 `EntitlementError` / "OpenCode Go subscription required":** the key's workspace has no active Go subscription. Check the selected workspace, or use your own member key on Go Teams.
   - **403 permission/scope error:** OpenCode's docs do not publish a scope requirement for `/usage`. If `Models: Read` is rejected, create a dedicated key with **Models: Request** (or reuse the key you already use for Go). Do not jump to All/Full access.

### 2. Create the Console API key

1. In the same Console, go to **Account** → **Personal API keys** → **Add API key**.
2. Set:
   - **Workspace:** the same workspace that holds your Go subscription.
   - **Key name:** for example `Go Buddy - Console usage`.
   - **Expiration:** the same bounded lifetime choice.
   - **Permissions:** **Restricted** (older label: **Custom**), with **Usage: Read**; set **everything else to None**, including Models and Spend limits/Budgets.
3. Create it and copy the key immediately. This must be a **personal** key, not a service-account key.
4. Verify both keys together with the probe:

   ```powershell
   $env:GO_KEY = "oc_sk_..."        # Go key
   $env:CONSOLE_KEY = "oc_sk_..."   # Console key
   powershell -NoProfile -ExecutionPolicy Bypass -File tools\probe.ps1
   Remove-Item Env:GO_KEY, Env:CONSOLE_KEY
   ```

   Sections `[1] Go usage` and `[2] Console identity` should return HTTP 200, with `[2]` showing `credential.kind = personal_key`. See [Live API probe](#live-api-probe-run-locally) for the Go billing-period and usage-summary checks.

When a key expires or is revoked, only its page shows an auth error (`GO KEY ERROR` or `CONSOLE KEY ERROR`). Enter replacement keys through the 10-second-hold setup portal; blank fields keep existing values. Keys are stored in plaintext NVS (see [Limits and security](#limits-and-security)).

## Build and flash

Prerequisites: PlatformIO Core (`pio`). The project uses the Arduino framework for ESP32-C3, Adafruit SSD1306/GFX, ArduinoJson 7 and Unity for native tests.

```powershell
pio run -e esp32c3                      # build .pio/build/esp32c3/firmware.bin
pio run -e esp32c3 -t upload            # flash over USB (hold BOOT, tap RESET if needed)
pio device monitor -b 115200            # optional serial log (no keys are printed)
```

Optional clean start before flashing: `pio run -e esp32c3 -t erase`.

### Native tests

The pure logic (UTC handling, formatting/line fitting, JSON parsing, touch timing, portal form rules) runs on the host with Unity.

- If `gcc` is on your PATH: `pio test -e native`
- On Windows without a system GCC (how this repo was verified): install the MinGW toolchain once with `pio platform install windows_x86`, then run `powershell -ExecutionPolicy Bypass -File tools\test-native.ps1` (it prepends `.platformio\packages\toolchain-gccmingw32\bin` to PATH).
- Combined check: `powershell -ExecutionPolicy Bypass -File tools\verify.ps1` runs the native tests and then `pio run -e esp32c3`.

Toolchain versions used: PlatformIO Core 6.2.0, `espressif32` 6.11.0 (arduino-esp32 2.0.17), Adafruit SSD1306 2.5.18, Adafruit GFX 2.0.1, ArduinoJson 7.4.3.

## First-time setup

1. Flash the firmware and power the board.
2. With no saved configuration, the OLED shows:

   ```
      GoBuddy Setup
   WiFi: GoBuddy-Setup
   Pass: gobuddy-setup
     192.168.4.1
   ```

3. Join the **GoBuddy-Setup** Wi-Fi network from a phone or PC (password `gobuddy-setup`). The captive portal normally opens automatically; otherwise browse to `http://192.168.4.1`.
4. Enter the 2.4 GHz Wi-Fi SSID and password, the Go API key and the Console personal API key (see [Keys you need](#keys-you-need)). Save; the device reboots and joins Wi-Fi.
5. Page 1 appears by default. Quick-tap the touch pad to cycle through pages 2 and 3 and back to page 1; when the API key % screen has more than one page of keys, taps advance to its next key page first.

Re-opening setup later: **hold the touch pad for 10 seconds** while the device is running. It disconnects, shows the setup screen and starts the `GoBuddy-Setup` AP again. Blank secret fields keep the previously saved values, so this is also how you rotate keys. The portal times out after 3 minutes and reboots. While the GoBuddy Setup screen is open, release the pad and hold it again for 10 seconds to reboot immediately without waiting for the timeout.

On the AP, keys and the Wi-Fi password are never rendered back into the HTML form; only the SSID is prefilled.

## Touch gestures

| Gesture | Action |
|---|---|
| Press < 1 s, release | Next page on release (1 → 2 → API key % pages → 1) |
| Press 1 s to < 10 s | Ignored |
| Hold 10 s | Open setup portal immediately; releasing does not flip the page |
| On setup screen: fresh 10 s hold | Reboot immediately (release first if the setup-opening hold is still pressed) |

The input is debounced for 30 ms. Page 1 is selected on every boot.

## What the screens show

All dates, resets and month boundaries are **UTC**.

### Page 1 — Go allowance

Data source: `GET https://opencode.ai/inference/go/v1/usage` with the Go key.

- `rolling` → `5-hour`, `weekly` → `Weekly`, `monthly` → `Monthly`; there is no header line.
- Percent is **used** (0–100), matching the API and Console. `status == "rate-limited"` is shown as 100% with a full bar. Unknown statuses fall back to the returned percent.
- Countdowns are computed locally from each `resetsAt` and right-aligned without an `in` prefix: `20d17h`, `1d12h`, `4h49m`, `49m`, `<1m`, `now`. For 100% figures the percent uses a 4-column field so the countdown still fits within 21 columns.
- Bars fill by used fraction; 1% shows a visible one-pixel sliver.
- The three sections start at the top and are spread over the 64 px display with 9 px gaps between them (labels at `y = 0, 24, 48`; bars at `y = 9, 33, 57`).

### Page 2 — Go billing-period usage

- Labels are `Period`, `Cost`, `Requests`, and `Tokens`, left-aligned; each value is right-justified to column 21.
- `Period  DEC 9 - JAN 9` — UTC dates of the current Go billing period, ending at the Go monthly meter's `monthly.resetsAt` (the same reset used by page 1's monthly countdown); the start is the same UTC date/time one calendar month earlier, with the day clamped for shorter months. For period dates too wide to leave a space after `Period`, the ` - ` separator is compacted to `-`.
- `Cost           $12.34` — `totalCostMicroCents / 100,000,000` (dollars). This is the Console usage amount, including Go usage inside the plan.
- `Requests         4321` — `totalRequests` shown as an exact integer (up to 12 digits fit one line; larger values fall back to compact).
- `Tokens           5.7M` — `totalInputTokens + totalOutputTokens + totalCacheReadTokens + totalCacheWrite5mTokens + totalCacheWrite1hTokens`, compact for large values. Output already includes reasoning tokens.
- Values adapt to the remaining width: money shows `<$0.01` for positive sub-cent amounts and cost falls back from cents to whole dollars to compact.
- The summary query sets `range=30d`, `from=<UTC date of the period start>`, `to=min(today UTC, reset date − 1 day)`, and `includeLegacyKeys=true`, matching Console's **This period** semantics: whole UTC days, never crossing the reset day, and including legacy-key usage that the public CSV export omits.

### Page 3 — API key % usage share

- Five rows per page, sorted by Cost descending across all keys, matching Console's `/usage/team?range=period&view=keys` table. Each row is `name share% cost` in 21 columns.
- Key names use up to 10 characters; share is the key's cost divided by the sum of all keys' cost for the period, rounded to the nearest percent; cost uses a 6-character field (full cents up to `$99.99`, otherwise whole dollars then compact `$12.3M`) with one space after the percent sign. For example: `Dev Laptop 50%  $5.00`.
- Zero-cost keys are omitted. If there are more than five keys with usage, tapping advances to the next page of keys (five per page) instead of leaving the screen; after the last key page, the next tap returns to Page 1. Shares always use the total across all keys, not just the current page.
- If refreshed key data shrinks the page count while a later page is open, the page index is clamped to the new last page.
- With no positive usage the screen shows `NO API KEY USAGE` on one page.
- Rows start at the top of the screen with 5 px of blank space between lines (13 px line pitch).
- Missing key names fall back to the service-account name, then `Removed key`.
- Uses the same current Go billing-period dates as page 2 and queries `GET https://opencode.ai/console/api/usage/keys?range=30d&from=<period start>&to=<period end cap>` (workspace-wide, no `userId` or `includeLegacyKeys`, exactly like the Console team keys view).

### Data sources

| Purpose | Endpoint |
|---|---|
| Go meters and period reset | `GET https://opencode.ai/inference/go/v1/usage` — also supplies `usage.monthly.resetsAt`, which anchors page 2's billing period |
| Member identity | `GET https://opencode.ai/console/api/v2/me` — must return `credential.kind == "personal_key"`; gives `credential.user.id` and `workspace.id` |
| Period usage stats | `GET https://opencode.ai/console/api/usage/summary?range=30d&from=YYYY-MM-DD&to=YYYY-MM-DD&userId=<id>&includeLegacyKeys=true` with `x-org-id: workspace.id` |
| API key usage share | `GET https://opencode.ai/console/api/usage/keys?range=30d&from=YYYY-MM-DD&to=YYYY-MM-DD` with `x-org-id: workspace.id` |

The usage-summary and usage-keys endpoints are internal and undocumented. If they fail, the affected page keeps its last good data (or shows `CONSOLE DATA UNAVAILABLE` before the first success). The probe below is intended to confirm these sources with your keys.

### Refresh, errors and staleness

- Go usage polls every 60 s; Console identity (once), period usage stats and API key share poll every 300 s; the billing-period anchor comes from the latest Go usage response. Both poll immediately after boot, after Wi-Fi reconnects, and when the UTC date changes. Countdowns tick locally every minute.
- Time syncs with NTP at boot/reconnect, and is resynchronized every 6 h. HTTPS is only attempted once UTC time is valid.
- **Auth errors (401/403 or a non-personal Console key)** replace only the affected page with `GO KEY ERROR` / `CONSOLE KEY ERROR`, the HTTP code, and `HOLD 10S TO SET UP`. The other page stays usable. Auth retries happen every 300 s; saving keys through the portal reboots the device.
- **Transient failures** (Wi-Fi loss, DNS/TLS/timeouts, 429/5xx, malformed responses) keep the last good values on the affected page and draw a 3×3 stale marker at the bottom-right. With no data yet, a status message is shown instead (`WIFI LOST ...`, `SYNCING TIME...`, `NO GO DATA YET ...`, `CONSOLE DATA UNAVAILABLE`). Backoff doubles per source up to 30 minutes and resets on success. Invalid bodies never overwrite the last good totals. Page 2 stats and page 3 key shares track their transient failures independently, while sharing the Console auth state.
- An encrypted TLS connection is always used (`WiFiClientSecure` with the GTS Root R4 PEM, redirects never followed because the request is built directly against `opencode.ai`). `setInsecure()` is never used.
- Each HTTPS request runs under **one 15-second budget** (5 s TCP connect timeout, 10 s TLS handshake timeout, then non-blocking reads against the same deadline for status, headers and body). A stalled connection or body aborts instead of hanging the main loop.
- Non-2xx response bodies are never read; only the status code is used. JSON bodies are capped (16 KB for Go usage and identity, 32 KB for Console usage summary and API key list) and response bodies are bounded by the same deadline.

## Live API probe (run locally)

`tools/probe.ps1` checks your keys and live API shapes without putting the keys on the OLED or in chat. It prints only status codes, IDs, billing-period timestamps and usage totals.

```powershell
$env:GO_KEY="..."       # your Go API key
$env:CONSOLE_KEY="..."  # your Console personal key
powershell -NoProfile -ExecutionPolicy Bypass -File tools\probe.ps1
```

What to check in its output:

1. **Go usage** returns HTTP 200 with `rolling`, `weekly`, `monthly` values.
2. **`/api/v2/me`** returns HTTP 200, `credential.kind = personal_key`, and non-empty `workspace.id` / `user.id`.
3. **Go billing period and usage summary**: the probe derives the period start as one calendar month before the Go monthly `resetsAt` (same as the device), prints the period timestamps, then calls `/api/usage/summary`. The printed `from..to` dates and `cost`, `requests`, `tokens` should match the device's page 2 and Console's current-period data. The summary includes legacy keys (`includeLegacyKeys=true`), which the device and probe both use. If Tokens differs for the same range, check the five-field token sum in `json_parse.cpp` and `test_parse_usage_summary_json`.
4. **API key usage share**: `/api/usage/keys` returns HTTP 200 for the same period, and the printed key names, shares and costs match Console's `/usage/team?range=period&view=keys` table and page 3. Shares are rounded percentages of total key cost; zero-cost keys are omitted.

## Verification status

Automated checks performed in this repo:

- `pio test -e native` (through `tools\test-native.ps1`): 18 tests PASS — UTC parsing/labels/dates/calendar-month math/billing-period query range, countdown/money/compact formats, exact page lines and 21-column edge cases (including API key paging, page clamping, share rounding and empty usage), JSON parsing for Go/identity/usage summary/API key usage with filters and large unrelated fields, HTTP status/header/chunk parsing, Console auth/backoff state, touch timing, setup form merge/escape.
- `pio run -e esp32c3`: SUCCESS (arduino-esp32 2.0.17, 320 KB RAM / 4 MB flash target; ~12.7% RAM, ~76.9% of the 1.25 MB app partition).
- Flashed over USB to the connected ESP32-C3; boot serial log shows `[go] ok`, `[console] identity ok`, `[console] stats ok`, `[console] keys ok (4 keys)` (no auth or transient failures).

Pending user-side checks (not run in this environment):

| Check | Status |
|---|---|
| Run `tools\probe.ps1` with real keys; confirm derived billing period, usage-summary totals and API key shares match Console | Awaiting user run |
| Flash on hardware (`pio run -e esp32c3 -t upload`) | Done (boot serial shows Go + Console stats/keys ok) |
| Fresh boot shows setup AP/password/URL; blank-key form rejected; saved config reboots into Wi-Fi join | Awaiting hardware |
| Page 1 values match the Go endpoint for all three windows | Awaiting hardware |
| Tap cycles pages (and API key % subpages); page 2 billing-period Cost/Requests/Tokens and page 3 API key shares match Console's current-period data | Awaiting hardware |
| Countdowns tick each minute; bars reflect percent used | Awaiting hardware |
| Hold 10 s opens setup without toggling; 5 s hold does nothing; fresh 10 s hold on setup reboots immediately; portal times out after 3 min; blank fields keep existing keys | Awaiting hardware |
| Invalid Console key → `CONSOLE KEY ERROR` on page 2 only; service-account key → `USE PERSONAL KEY`; restoring recovers | Awaiting hardware |
| Wi-Fi drop or bad Go key → stale marker (with cached data) or auth error on the affected page only; restoring recovers | Awaiting hardware |
| Serial monitor shows no API keys | Awaiting hardware |

## Troubleshooting

| Symptom | What to check |
|---|---|
| Screen stays blank | Wiring on GPIO 8/9, OLED address `0x3C`, 3.3 V supply; try another USB cable/port. |
| Screen is mirrored or offset | Your 0.96" module may be an SH1106/SH1107 variant rather than SSD1306; this firmware targets SSD1306 128×64 at `0x3C`. |
| Setup AP not visible | Hold the touch pad 10 s; confirm TTP223 VCC/GND and signal on GPIO 7; ensure the sensor is in momentary active-high mode. |
| Wi-Fi will not connect | ESP32-C3 needs a **2.4 GHz** network; check SSID/password via the 10 s hold portal; move closer to the router. |
| `GO KEY ERROR 401/403` on page 1 | Go key is invalid/expired, belongs to a workspace without Go, or lacks the `Models` permission `/usage` needs. Verify it with the curl command in [Keys you need](#keys-you-need), then re-enter a valid key through the portal. |
| `CONSOLE KEY ERROR` on page 2 or 3 | Console key invalid/expired or missing Usage: Read. `USE PERSONAL KEY` means a service-account key was used; create a personal key. |
| Page 2 Cost/Requests/Tokens differ from Console | Page 2 covers the current Go billing period: whole UTC days from one calendar month before the Go monthly reset through today, capped at the day before the reset, with `includeLegacyKeys=true`. Console's `/usage/me` defaults to **Today** without `?range=`; compare the same dates/period. |
| Page 3 API key shares differ from Console | Page 3 mirrors `/usage/team?range=period&view=keys`: same current-period dates, workspace-wide keys, cost metric, sorted descending and split across pages of five. Zero-cost keys are omitted and names are truncated to 10 characters; tap to advance pages. |
| Values look frozen with a small dot bottom-right | Stale marker: the last fetch failed transiently (Wi-Fi, DNS, timeout, 429/5xx). The device keeps the last good values and retries with backoff. |
| A quick tap was ignored | A blocking HTTPS call may have been in progress (up to 15 s timeout, usually ~1 s). Tap again; see Limits. |
| SuperMini LED glows faintly | On some boards it is tied to GPIO 8 (I²C SDA) and follows bus traffic; cosmetic. |

## Limits and security

- **Plaintext NVS**: keys are stored unencrypted in flash. Physical access to the board can recover them. Use a restricted Console personal key (Usage: Read) and rotate via the setup portal if the device is lost. Flash encryption is not enabled.
- **10 s hold opens the portal**: anyone with physical access can reconfigure the device. The AP is WPA2-protected with the fixed password shown on the OLED and in this README; it is not a secret from someone holding the device.
- **Blocking HTTP**: network calls run in the main loop; a tap that happens entirely during a fetch may be missed. Marked with `# ponytail:` in `src/main.cpp`; ISR-captured touch is the upgrade path.
- **Usage summary and API keys every 5 minutes**: uses the Go monthly reset as the billing-period anchor, then fetches Console's internal usage summary (`/console/api/usage/summary`, with `includeLegacyKeys=true`) and API key breakdown (`/console/api/usage/keys`) for the same dates. Console rate limits (300 req/min) are far away.
- **UTC only**: dates, countdowns and billing-period query days are UTC. Local time zones are intentionally not applied.
- **Usage endpoints may change**: usage summary and API key breakdown are internal and undocumented. Each page keeps its last good data with a stale marker, or shows `CONSOLE DATA UNAVAILABLE` before the first success, instead of inventing numbers.
- **No OTA, battery, LED, audio visualizer, games or clock animations**. Flashing and updates are over USB.
- **GTS Root R4 trust anchor**: if `opencode.ai` ever moves to another CA, TLS fails closed and the PEM in `src/certs.h` must be updated.

## Project layout

```
platformio.ini
lib/gobuddy_core/           pure host-testable logic (UTC, format, JSON parse, touch, setup form)
src/                        ESP32 firmware (HTTP, API adapters, portal, touch, UI, main)
test/test_core/             Unity native tests
tools/probe.ps1             live API probe (keys from environment only)
tools/test-native.ps1       native tests via MinGW toolchain on Windows
tools/verify.ps1            native tests + ESP32-C3 build
docs/superpowers/           approved design and implementation plan
```

## Credits

- Hardware design and enclosure: Keralots, [3€ Super simple PC monitoring/clock OLED 0.96"](https://makerworld.com/en/models/2051935) and [SmallOLED-PCMonitor](https://github.com/Keralots/SmallOLED-PCMonitor).
- This firmware is an independent project, not affiliated with or endorsed by OpenCode/Anomaly or the hardware design's author.
