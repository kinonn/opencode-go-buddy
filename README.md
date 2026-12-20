# OpenCode Go Buddy

A standalone ESP32-C3 desk display for a single OpenCode Go subscriber.

- **Page 1** shows the Go 5-hour, weekly and monthly allowance meters with percent used, reset countdowns and bars.
- **Page 2** shows the member's monthly Console budget (limit, left, spent, reset date, bar) and month-to-date UTC **Cost / Requests / Tokens**.
- A quick tap on the TTP223 touch sensor flips the pages.
- No companion app: the ESP32 talks to OpenCode over HTTPS.

| Page 1 (default) | Page 2 |
|---|---|
| `GO        RENEW JAN 9` | `MONTHLY BUDGET $50.00` |
| `5-HOUR   0%     4h49m` + bar | `LEFT $50.00/$50.00` + bar |
| `WEEKLY   2%     1d12h` + bar | `SPENT $0.00 RST JAN 1` |
| `MONTHLY  1%    20d17h` + bar | `COST $12.34  REQ 4321` / `TOKENS 5.7M` |

The OLED is 128×64 monochrome with a 5×7 pixel font (21 columns), so both pages are compact adaptations of the wider Console screenshots.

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

Go Buddy uses two separate **personal** API keys, both created in the same Console workspace. Keep them separate: the Go key cannot call models, and the Console key can only read usage and budget data, not run inference.

| Key | Used for | Permissions |
|---|---|---|
| **Go API key** | Page 1 (`GET /inference/go/v1/usage`) | **Models: Read** only |
| **Console API key** | Page 2 (identity, usage summary, budget) | **Usage: Read**, **Spend limits: Read** only |

Permission labels in the Console have changed over time: **Restricted** was previously called **Custom**, and **Spend limits** was previously **Budgets**. Match by resource and level. Use personal keys for both. Page 2 specifically requires a personal Console key because the budget and usage belong to you as a member; service-account keys are rejected there.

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
   - **Workspace:** the same workspace that holds your Go subscription and monthly member budget.
   - **Key name:** for example `Go Buddy - Console usage`.
   - **Expiration:** the same bounded lifetime choice.
   - **Permissions:** **Restricted** (older label: **Custom**), with **Usage: Read** and **Spend limits: Read** (older label: **Budgets: Read**); set **everything else to None**, including Models.
3. Create it and copy the key immediately. This must be a **personal** key, not a service-account key.
4. Verify both keys together with the probe:

   ```powershell
   $env:GO_KEY = "oc_sk_..."        # Go key
   $env:CONSOLE_KEY = "oc_sk_..."   # Console key
   powershell -NoProfile -ExecutionPolicy Bypass -File tools\probe.ps1
   Remove-Item Env:GO_KEY, Env:CONSOLE_KEY
   ```

   Sections `[1] Go usage` and `[2] Console identity` should return HTTP 200, with `[2]` showing `credential.kind = personal_key`. See [Live API probe](#live-api-probe-run-locally) for the usage-summary and budget checks.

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
5. Page 1 appears by default. Quick-tap the touch pad to flip to page 2.

Re-opening setup later: **hold the touch pad for 10 seconds** while the device is running. It disconnects, shows the setup screen and starts the `GoBuddy-Setup` AP again. Blank secret fields keep the previously saved values, so this is also how you rotate keys. The portal times out after 3 minutes and reboots. While the GoBuddy Setup screen is open, release the pad and hold it again for 10 seconds to reboot immediately without waiting for the timeout.

On the AP, keys and the Wi-Fi password are never rendered back into the HTML form; only the SSID is prefilled.

## Touch gestures

| Gesture | Action |
|---|---|
| Press < 1 s, release | Flip page (tap) on release |
| Press 1 s to < 10 s | Ignored |
| Hold 10 s | Open setup portal immediately; releasing does not flip the page |
| On setup screen: fresh 10 s hold | Reboot immediately (release first if the setup-opening hold is still pressed) |

The input is debounced for 30 ms. Page 1 is selected on every boot.

## What the screens show

All dates, resets and month boundaries are **UTC**.

### Page 1 — Go allowance

Data source: `GET https://opencode.ai/inference/go/v1/usage` with the Go key.

- `rolling` → `5-HOUR`, `weekly` → `WEEKLY`, `monthly` → `MONTHLY`.
- Percent is **used** (0–100), matching the API and Console. `status == "rate-limited"` is shown as 100% with a full bar. Unknown statuses fall back to the returned percent.
- `RENEW JAN 9` is the UTC date of `monthly.resetsAt` (the year is omitted to fit 21 columns).
- Countdowns are computed locally from each `resetsAt` and right-aligned without an `in` prefix: `20d17h`, `1d12h`, `4h49m`, `49m`, `<1m`, `now`. For 100% figures the percent uses a 4-column field so the countdown still fits within 21 columns.
- Bars fill by used fraction; 1% shows a visible one-pixel sliver.

### Page 2 — Console budget and month-to-date usage

- `MONTHLY BUDGET $50.00` — limit of the member's monthly Console budget.
- `LEFT $50.00/$50.00` — `max(0, limit − spent) / limit`; the bar fills by `spent / limit` (empty at $0 spent, full when reached). It clamps at 100%.
- `SPENT $0.00 RST JAN 1` — spent against that budget and its UTC reset date (monthly Console budgets reset on the 1st).
- `COST`, `REQ`, `TOKENS` — your month-to-date UTC usage, matching Console **My usage** when **This month** (`?range=mtd`) is selected:
  - **Cost** = `totalCostMicroCents / 100,000,000` (dollars). This is the Console usage amount, including Go usage inside the plan; it can be non-zero while budget `spent` is `$0.00`, because in-plan Go usage does not count against Console budgets.
  - **Requests** = `totalRequests`.
  - **Tokens** = `totalInputTokens + totalOutputTokens + totalCacheReadTokens + totalCacheWrite5mTokens + totalCacheWrite1hTokens`. Output already includes reasoning tokens.
  - The query sets `range=30d`, `from=YYYY-MM-01`, `to=YYYY-MM-DD` (UTC), and `includeLegacyKeys=true`, exactly like Console's My usage page for a Go subscriber. Legacy keys matter: Console includes that usage, while the public CSV export omits it.
  - Large numbers are compacted (`1.3K`, `5.7M`). Money shows `<$0.01` for positive sub-cent amounts. Each line adapts (drop cents, then compact) so it fits 21 columns.
  - Console's `/usage/me` URL **without** `?range=` shows **Today** (since local midnight), not month-to-date. Add `?range=mtd` (or pick **This month**) when comparing with page 2.

### Data sources

| Purpose | Endpoint |
|---|---|
| Go meters | `GET https://opencode.ai/inference/go/v1/usage` |
| Member identity | `GET https://opencode.ai/console/api/v2/me` — must return `credential.kind == "personal_key"`; gives `credential.user.id` and `workspace.id` |
| Month-to-date stats | `GET https://opencode.ai/console/api/usage/summary?range=30d&from=YYYY-MM-01&to=YYYY-MM-DD&userId=<id>&includeLegacyKeys=true` with `x-org-id: workspace.id`; same query Console's My usage page sends for **This month** |
| Monthly budget | `GET https://opencode.ai/console/api/policies/current-budgets` (internal endpoint used by OpenCode's own Usage dialog) with `x-org-id: workspace.id`; if that returns 403/404 or an empty array, falls back to `GET https://opencode.ai/console/api/v2/budgets/members` |

The usage-summary and current-budgets endpoints are internal and undocumented (the public budgets fallback is deprecated). If the summary fails, page 2 keeps the last good stats; if neither budget endpoint works for your account, page 2 shows `MONTHLY BUDGET N/A / BUDGET UNAVAILABLE` while still showing Cost / Requests / Tokens. The probe below is intended to confirm these sources with your keys.

### Refresh, errors and staleness

- Go usage polls every 60 s; Console identity (once), stats and budget poll every 300 s. Both poll immediately after boot, after Wi-Fi reconnects, and when the UTC date changes. Countdowns tick locally every minute.
- Time syncs with NTP at boot/reconnect, and is resynchronized every 6 h. HTTPS is only attempted once UTC time is valid.
- **Auth errors (401/403 or a non-personal Console key)** replace only the affected page with `GO KEY ERROR` / `CONSOLE KEY ERROR`, the HTTP code, and `HOLD 10S TO SET UP`. The other page stays usable. Auth retries happen every 300 s; saving keys through the portal reboots the device.
- **Transient failures** (Wi-Fi loss, DNS/TLS/timeouts, 429/5xx, malformed responses) keep the last good values on the affected page and draw a 3×3 stale marker at the bottom-right. With no data yet, a status message is shown instead (`WIFI LOST ...`, `SYNCING TIME...`, `NO GO DATA YET ...`, `CONSOLE DATA UNAVAILABLE`). Backoff doubles per source up to 30 minutes and resets on success. Invalid bodies never overwrite the last good totals.
- An encrypted TLS connection is always used (`WiFiClientSecure` with the GTS Root R4 PEM, redirects never followed because the request is built directly against `opencode.ai`). `setInsecure()` is never used.
- Each HTTPS request runs under **one 15-second budget** (5 s TCP connect timeout, 10 s TLS handshake timeout, then non-blocking reads against the same deadline for status, headers and body). A stalled connection or body aborts instead of hanging the main loop.
- Non-2xx response bodies are never read; only the status code is used. JSON bodies are capped (16 KB for Go usage and identity, 32 KB for Console usage summary and budgets) and response bodies are bounded by the same deadline.

## Live API probe (run locally)

`tools/probe.ps1` checks your keys and live API shapes without putting the keys on the OLED or in chat. It prints only status codes, IDs, budget numbers and usage totals.

```powershell
$env:GO_KEY="..."       # your Go API key
$env:CONSOLE_KEY="..."  # your Console personal key
powershell -NoProfile -ExecutionPolicy Bypass -File tools\probe.ps1
```

What to check in its output:

1. **Go usage** returns HTTP 200 with `rolling`, `weekly`, `monthly` values.
2. **`/api/v2/me`** returns HTTP 200, `credential.kind = personal_key`, and non-empty `workspace.id` / `user.id`.
3. **Console usage summary** returns HTTP 200, and its `cost`, `requests` and `tokens` match the **Cost / Requests / Tokens** cards in Console **My usage** with **This month** selected (`https://opencode.ai/console/wrk_.../usage/me?range=mtd`). The summary includes legacy keys (`includeLegacyKeys=true`), which the device and probe both use. If Tokens differs for the same range, check the five-field token sum in `json_parse.cpp` and `test_parse_usage_summary_json`.
4. **Current budgets (internal)** returns HTTP 200 with your monthly budget, or 403/404.
5. **Member budgets (public)** returns HTTP 200 with your `user_id` entry, or 403/404.

At least one of (4)/(5) should return your monthly budget (limit, spent, reset). If neither does, the device will show `BUDGET UNAVAILABLE`; do not hardcode a budget amount.

## Verification status

Automated checks performed in this repo:

- `pio test -e native` (through `tools\test-native.ps1`): 16 tests PASS — UTC parsing/labels/date formatting, countdown/money/compact formats, exact page lines and 21-column edge cases, JSON parsing for Go/identity/usage summary/budgets with filters and large unrelated fields, HTTP status/header/chunk parsing, Console auth/backoff state, touch timing, setup form merge/escape.
- `pio run -e esp32c3`: SUCCESS (arduino-esp32 2.0.17, 320 KB RAM / 4 MB flash target; ~12.7% RAM, ~76% of the 1.25 MB app partition).

Pending user-side checks (not run in this environment):

| Check | Status |
|---|---|
| Run `tools\probe.ps1` with real keys; confirm identity, budget source and that usage-summary totals match Console | Awaiting user run |
| Flash on hardware (`pio run -e esp32c3 -t upload`) | Awaiting hardware |
| Fresh boot shows setup AP/password/URL; blank-key form rejected; saved config reboots into Wi-Fi join | Awaiting hardware |
| Page 1 values match the Go endpoint for all three windows | Awaiting hardware |
| Tap flips pages; page 2 budget and month-to-date Cost/Requests/Tokens match Console My usage (This month) | Awaiting hardware |
| Countdowns tick each minute; bars reflect percent used and spent fraction | Awaiting hardware |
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
| `CONSOLE KEY ERROR` on page 2 | Console key invalid/expired or missing Usage: Read / Spend limits: Read. `USE PERSONAL KEY` means a service-account key was used; create a personal key. |
| `MONTHLY BUDGET N/A / BUDGET UNAVAILABLE` | Neither budget endpoint returned a budget for your member. Cost/Requests/Tokens still work. Run the probe to see which endpoint answered. |
| Page 2 Cost/Requests/Tokens differ from Console | Console `/usage/me` without `?range=` shows **Today** (since local midnight), not month-to-date. Pick **This month** or open `/usage/me?range=mtd`. The device sends the same summary query with `includeLegacyKeys=true`; the public CSV export omits legacy-key usage. |
| Values look frozen with a small dot bottom-right | Stale marker: the last fetch failed transiently (Wi-Fi, DNS, timeout, 429/5xx). The device keeps the last good values and retries with backoff. |
| A quick tap was ignored | A blocking HTTPS call may have been in progress (up to 15 s timeout, usually ~1 s). Tap again; see Limits. |
| SuperMini LED glows faintly | On some boards it is tied to GPIO 8 (I²C SDA) and follows bus traffic; cosmetic. |

## Limits and security

- **Plaintext NVS**: keys are stored unencrypted in flash. Physical access to the board can recover them. Use a restricted Console personal key (Usage: Read + Spend limits: Read) and rotate via the setup portal if the device is lost. Flash encryption is not enabled.
- **10 s hold opens the portal**: anyone with physical access can reconfigure the device. The AP is WPA2-protected with the fixed password shown on the OLED and in this README; it is not a secret from someone holding the device.
- **Blocking HTTP**: network calls run in the main loop; a tap that happens entirely during a fetch may be missed. Marked with `# ponytail:` in `src/main.cpp`; ISR-captured touch is the upgrade path.
- **Usage summary every 5 minutes**: fetches the same internal Console summary endpoint (`/console/api/usage/summary`) its My usage page uses, with `includeLegacyKeys=true`. Console rate limits (300 req/min) are far away.
- **UTC only**: dates, countdowns and month-to-date windows are UTC. Local time zones are intentionally not applied.
- **Stats and budget endpoints may change**: the usage-summary and current-budgets endpoints are internal and undocumented, and the public budgets fallback is deprecated. The UI degrades to stale data or `BUDGET UNAVAILABLE` instead of inventing numbers.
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
