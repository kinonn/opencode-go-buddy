# OpenCode Go Buddy — Design

Date: 2026-12-19
Status: Approved

## Intent

A standalone desk display for a single OpenCode Go subscriber. Page 1 shows the three Go allowance windows; page 2 shows the member's monthly Console budget and month-to-date usage. A quick tap on a TTP223 touch sensor flips the pages. No companion app.

Hardware follows Keralots' "3€ Super simple PC monitoring/clock OLED 0.96\"" design:
- https://makerworld.com/en/models/2051935
- https://github.com/Keralots/SmallOLED-PCMonitor

## Locked decisions

| Area | Decision |
|---|---|
| Hardware | ESP32-C3 SuperMini + 0.96" 128×64 SSD1306 OLED (I²C, SDA GPIO 8, SCL GPIO 9) + TTP223 (signal GPIO 7). Optional LED omitted. |
| Firmware | PlatformIO + Arduino C++, Adafruit SSD1306/GFX, ArduinoJson. |
| Data path | Standalone: the ESP32 calls OpenCode directly over HTTPS. No companion app. |
| Layout | Every field from both screenshots, compact 1× pixel text; two pages, tap toggles. |
| Page 2 period | Month-to-date, UTC calendar month. |
| Budget | The one monthly Console budget on the member account. |
| Keys | Go key for page 1; personal Console key with Custom permissions Usage: Read + Spend limits: Read for page 2. |

## Hardware

- ESP32-C3 SuperMini (2.4 GHz Wi-Fi only, no PSRAM).
- 0.96" SSD1306 128×64 1-bit I²C OLED at 0x3C: SDA GPIO 8, SCL GPIO 9, VCC 3.3 V, GND.
- TTP223: I/O GPIO 7, VCC 3.3 V, GND; momentary mode, active high.
- Case: MakerWorld v3 profile for 0.96" with TTP223 slot. STLs are not redistributed; the case has its own license.
- Some SuperMini boards have an LED tied to GPIO 8 that may glow during I²C traffic (cosmetic).
- Optional filament LED, audio visualizer, games, clock animations and OTA are out of scope.

## Screens (128×64, 21 columns, stock 5×7 font)

```text
PAGE 1 (default)                 PAGE 2
GO        RENEW JAN 9            MONTHLY BUDGET $50.00
5-HOUR   0%  in 4h49m            LEFT $50.00/$50.00
[bar]                            [bar]
WEEKLY   2%  in 1d12h            SPENT $0.00 RST JAN 1
[bar]                            COST $12.34  REQ 4321
MONTHLY  1% in 20d17h            TOKENS 5.7M
[bar]
```

- All dates, countdowns and month boundaries are UTC. `RENEW JAN 9` comes from the Go monthly `resetsAt`.
- Bars are an outlined track with fill = used fraction. Page 2 fills by `spent / limit`. 1% gets a visible sliver.
- Countdowns: `XdYh`, `XhYm`, `Xm`, `<1m`, `now`; update locally every minute. If `in …` would not fit for 100%, the percent uses a 4-column field and `in ` is dropped.
- Money uses whole microcents; left = `max(0, limit − spent)`. Formatting compacts values when needed so every line is ≤ 21 columns.
- Go status `rate-limited` displays as 100% and a full bar; `ok` shows the returned percent. Unknown statuses fall back to the returned percent.
- If no Console budget source works, page 2 keeps Cost/Requests/Tokens and shows the budget block as unavailable; it never invents a "left" figure.
- Failure views: 401/403 from a source replaces only the affected page with a short auth-error screen pointing to hold-to-setup; the other page keeps working. Transient failures keep last good values on that page with a small stale marker; before any good data a status/message screen is shown. Partial CSV streams never overwrite good totals.

## Data sources

| Piece | Request |
|---|---|
| Go meters | `GET https://opencode.ai/inference/go/v1/usage` with the Go key. `rolling` / `weekly` / `monthly` → 5-HOUR / WEEKLY / MONTHLY. |
| Member identity | `GET https://opencode.ai/console/api/v2/me` with the Console key. Must be a `personal_key`; gives `credential.user.id` and `workspace.id`. |
| Cost, Requests, Tokens | `GET https://opencode.ai/console/api/v2/usage/export?range=90d&user_id=<id>` with the Console key. CSV streamed through a fixed buffer, filtered to the current UTC month. Tokens = input + output + cache_read + cache_write_5m + cache_write_1h. Cost = sum of `cost_micro_cents`. |
| Monthly budget | First working source from the bring-up probe: (a) `GET https://opencode.ai/console/api/policies/current-budgets` with the personal key + `x-org-id` (internal; used by OpenCode's own Usage dialog); or (b) `GET https://opencode.ai/console/api/v2/budgets/members` (public spec, marked deprecated). Pick the member's monthly all-spend budget. |

Budget endpoints are probe-dependent: (a) is internal and (b) is deprecated. If neither works, the budget block is shown as unavailable. The rest of the device does not depend on the outcome.

## Runtime behavior

- Setup: missing Wi-Fi or keys starts an AP `GoBuddy-Setup` (WPA2 password `gobuddy-setup`, shown on the OLED) at `http://192.168.4.1`. Form: 2.4 GHz SSID/password, Go key, Console key. Stored in NVS; secrets write-only (blank keeps existing). Save → reboot. Holding touch 3 s reopens setup; no reflashing needed.
- Touch: press < 1 s → toggle on release; 1 s to < 3 s → ignored; 3 s while held → open setup immediately. Page 1 on boot. 30 ms debounce.
- Polling: Go every 60 s; Console (identity if missing, stats, budget) every 300 s. Immediate fetch at boot and when the UTC date changes. Countdowns tick locally. NTP sync at boot and every 6 h; HTTPS waits for valid time.
- Backoff doubles per source on transient errors up to 30 min; auth failures retry at 300 s.
- HTTPS: `WiFiClientSecure` with GTS Root R4 PEM verification, valid NTP time, redirects disabled. Keys sent only in `Authorization` headers, never shown again on OLED or portal page, never logged.
- Keys sit in plaintext NVS; the restricted Console key limits exposure. No flash encryption.

## Build shape

- PlatformIO project. Pure logic lives in `lib/gobuddy_core` and is tested natively with Unity. Hardware/network modules live in `src/`.
- Deliverables: firmware source, `platformio.ini`, tests, `tools/probe.ps1`, README (BOM, wiring, case link/attribution, key setup, portal, API notes, verification checklist, troubleshooting).

## Deliberate limits / out of scope

- Compact monochrome adaptation, not a copy of the color UI. UTC only.
- No PC bridge, OTA, battery, LED, animations, team views, budget editing, or 3D-file redistribution.
- 90-day CSV re-fetched every 5 minutes is intentionally simple (single member, tiny file).
- Touch is polled in the main loop, so a tap during a blocking HTTPS call may be missed; upgrade to interrupt capture if it bites.
