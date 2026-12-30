# AGENTS.md

Guidance for coding agents working in **OpenCode Go Buddy** (ESP32-C3 OLED display + Go MQTT backend).

## Repository map

| Path | Responsibility |
|---|---|
| `backend/` | Headless Go service: polls OpenCode, normalizes data, publishes MQTT state/status/config/availability, serves `/healthz`, publishes HA MQTT Discovery |
| `src/` | ESP32-C3 Arduino firmware: Wi-Fi/NTP, MQTT-only client, setup portal, touch, OLED UI |
| `lib/gobuddy_core/` | Pure host-testable C++ logic: UTC helpers, formatting/line fitting, state/status JSON parsers, touch logic, setup form validation |
| `test/test_core/` | Unity native tests for `gobuddy_core` |
| `tools/` | `probe.ps1` (live API probe), `test-native.ps1`, `verify.ps1` |
| `docs/superpowers/` | Historical design/plan for the earlier direct-HTTPS firmware; do not treat as current architecture |

Key backend files: `config.go` (settings/env/patch/pause), `opencode.go` (API client/normalization), `state.go` (state/status JSON + change tracker), `discovery.go` (16 HA discovery configs), `main.go` (service, MQTT runner/scheduler, health, config commands).

## Build and test commands

Run from the repo root unless noted.

```powershell
# Backend
cd backend
go test ./...
go vet ./...
go build .

# Firmware
pio run -e esp32c3

# Native tests (Windows without system gcc: uses PlatformIO's MinGW toolchain)
powershell -NoProfile -ExecutionPolicy Bypass -File tools\test-native.ps1

# Native tests + firmware build
powershell -NoProfile -ExecutionPolicy Bypass -File tools\verify.ps1
```

- Use PlatformIO Core 6.2.0+; older 6.1.19 fails ESP32 `.d` dependency builds on Windows.
- Backend Docker: `docker build -t opencode-go-buddy-backend:test backend`; `docker compose` config lives in `backend/compose.yaml` and expects `backend/.env`.
- Hardware build dependencies: Adafruit SSD1306/GFX, ArduinoJson 7, PubSubClient 2.8, and BoopFace 0.2.3 (MIT, screen saver). Keep dependencies permissively licensed; do not add GPL libraries to this MIT repo.
- `.gitattributes` enforces LF for source/docs/shell/Docker and CRLF checkout for `.ps1/.bat/.cmd`. Do not commit `.env`, `.pio/`, `.vscode/`, or built executables.

## Architecture and data flow

1. Backend polls OpenCode with two keys: Go key (`GET /inference/go/v1/usage`) and Console personal key (`/console/api/v2/me`, `/console/api/usage/summary`, `/console/api/usage/keys`). There are no webhooks/change feeds; polling is required.
2. Backend normalizes into canonical `State` JSON and publishes retained `<base>/state` **only on change** (`ChangeTracker`).
3. Backend publishes retained `<base>/status`, `<base>/availability` (LWT `offline`), per-source `<base>/availability/{go,billing,keys}`, retained `<base>/config`, and subscribes `<base>/config/set`.
4. HA uses MQTT Discovery under `<prefix>/...` (`homeassistant` by default), 16 configs under one device. ESP32 subscribes to state/status/availability only; it has no API keys or HTTPS code.

## Backend invariants

- Default settings: Go poll `60s`, Console poll `300s`, pause `00:00:00`–`09:00:00` local `TZ`. `backend/.env.example` currently sets `GO_POLL_INTERVAL=300s`; defaults remain 60s in code/compose. Intervals are `10`–`3600` seconds.
- Pause semantics: start inclusive, end exclusive, cross-midnight supported, equal start/end disables pause. **No OpenCode requests during pause**; pause must not mark data stale. Polling resumes immediately on pause end. Timezone comes from `TZ` env via explicit `time.LoadLocation` (embedded tzdata); `time.Local` is only the fallback.
- Startup loads retained config/state/status before first poll so restarts inside a pause keep last good state/status and make no API calls.
- `ParseConfigPatch` rejects empty patches, unknown fields, out-of-range intervals, and invalid clock strings. On valid update publish retained config and apply immediately; on invalid patch republish current config retained. Env config fields are initial defaults; retained `<base>/config` wins after first publish.
- State sections: `go` (rolling/weekly/monthly `{percent,resets_at}`), `billing` (`period_start,period_reset,cost_micro_cents,requests,tokens`), `api_keys` (`[{name,share_percent,cost_micro_cents,cost_usd,tokens}]`). Sections are omitted until their source succeeds; a successful empty keys list is `"api_keys": []`.
- Go normalization: `status == "rate-limited"` → 100; otherwise clamp percent 0–100; percent floor to int; `resets_at` UTC ISO.
- Billing period: `start = OneMonthBeforeUTC(monthly.resetsAt)` with day clamping; query dates from start UTC date through `min(today UTC, reset day − 1)`; summary query includes `includeLegacyKeys=true` and `userId`; keys query is workspace-wide only (`x-org-id`), no `includeLegacyKeys` or `userId`.
- API keys: drop keys with neither cost nor tokens, sort cost descending then name ascending, round cost share half-up against total positive cost (`0` when no key cost), fallback name `serviceAccountName` then `Removed key`, `cost_usd = microcents / 1e8`, keep per-key period `tokens`.
- Status values: `ok`, `stale`, `auth` with HTTP `code` (`0` for non-personal Console key). A transient failure must not clear an existing `auth` state. `statusFromError` maps 401/403 to auth, other failures to stale. Availability for a source is `online` only when `ok`.
- Health `/healthz`: HTTP 200 when MQTT connected, 503 otherwise; JSON includes `status`, `mqtt_connected`, `paused`, and per-source `state/code/last_attempt/last_success`. No web UI.
- MQTT credentials/keys must never be logged. State/config/status publishes are retained QoS 1. Reconnect republishes discovery/config/status/state/availability snapshots and resets trackers.
- Compose exposes port `4000` and uses `LISTEN_ADDR=:4000` (code fallback is `:8080`); changing `LISTEN_ADDR` requires matching Compose port/healthcheck updates.

## ESP32 firmware invariants

- MQTT-only via `PubSubClient` (plain TCP 1883, no auth). Do not reintroduce direct HTTPS/API call code, certs, or API keys on device; legacy NVS keys `gokey`/`ckey` are removed in `config_store::load`.
- App config NVS keys: `ssid`, `wpass`, `mhost`, `mport` (uint16 default 1883), `mtopic` (default `opencode-go-buddy`). `complete()` requires SSID, host, positive port, topic. Incomplete config opens setup AP `GoBuddy-Setup` / password `gobuddy-setup` / `192.168.4.1` with 3-minute timeout.
- Setup portal form fields: `ssid`, `wpass`, `mhost`, `mport`, `mtopic`. Host is hostname/IP only (no scheme, colon, or port; port is separate). Blank Wi-Fi password keeps current pass only if SSID unchanged, otherwise open network. All validation lives in `lib/gobuddy_core/.../setup_form.*`.
- Touch: <1 s tap exits screen saver without changing pages, otherwise cycles pages (tap on key page advances subpage, then returns to Page 1); 1-2 s ignored; 2 s hold enters robo-eyes screen saver once; 10 s hold opens setup once; fresh 10 s hold on setup reboots immediately; continuing a 2 s hold reaches setup at 10 s. 30 ms debounce. Page 1 on boot.
- Screen saver: `cxlab/BoopFace@^0.2.3` (MIT) `Eyes` picks a random `Action` (`random(Action::Count)`) on each entry and switches to a different random `Action` every 5–10 s (`random(5000, 10001)`, wrap-safe `millis()` delta), 25 fps in a static 128x64 1-bit buffer (1024 bytes), rendered with `drawBitmap`; any subscribed MQTT callback exits it back to the same page, as does a tap. It also auto-enters after 10 minutes (600000 ms, wrap-safe `millis()` delta) without a new subscribed MQTT message or touch tap; MQTT callbacks and taps reset `lastActivityMs`.
- MQTT client ID and DHCP hostname both use `gobuddy-<6 hex chip suffix>`; buffer 8192 bytes (`kMqttBufferSize`); subscribes QoS 1 to state/status/availability; retained state/status parsed with `parseStateJson`/`parseStatusJson` (all-or-nothing per message; leave prior cached data on malformed input).
- View/state mapping: auth status takes precedence per source (`GO KEY ERROR` / `CONSOLE KEY ERROR`, second line HTTP code or `USE GO KEY`/`USE PERSONAL KEY`, third line `CHECK BACKEND`). `stale` or auth marks data with 3×3 dot at `(124,60)`. Backend availability `offline`/MQTT loss marks all data stale; no-data messages: `NO GO DATA YET\nRETRYING...` (Go), `CONSOLE DATA\nUNAVAILABLE` (billing/keys), `BACKEND OFFLINE...` / link messages when offline.
- OLED 128×64 SSD1306 I²C address `0x3C` (SDA 8, SCL 9); touch GPIO 7. Every rendered line is max 21 columns.
- Page 1: labels `5-hour`/`Weekly`/`Monthly` at the 4 px top margin, 22 px section pitch, bars 9 px below each label. Countdowns local from UTC reset epoch. Page 2: 4 px top margin, labels `Period`/`Cost`/`Requests`/`Tokens`, values right-justified; period date label compacts ` - ` to `-` if needed; cost/requests/tokens compact fallbacks. Page 3: 4 px top margin, 5 rows/page, 13 px pitch, names 10 chars, share 4-char right-aligned, cost 6-char field, zero-cost omitted, global total cost shares, `NO API KEY USAGE` when empty. Page 4: same layout, sorted by tokens descending, compact tokens to 1 decimal place in 6-char field, zero-token omitted, global total token shares. Taps cycle Page 1 → Page 2 → Page 3 subpages → Page 4 subpages → Page 1.
- Formatting/parsing helpers live in `lib/gobuddy_core` and are covered by native tests; keep UI/network layers thin and pure logic testable.

## Conventions and safety

- **Public repo hygiene:** never commit real API keys, account names, service-account names, usage figures, personal paths, or `.env`. Use synthetic names/values in README, docs, and tests (e.g. `Dev Laptop`, `QA Runner`, `Tablet`, `ops: ci agent`). Keep README user-facing and concise; API-key walkthrough is intentionally retained. Put implementation details/invariants in this file or code comments instead.
- **Tests:** non-trivial logic needs a runnable check (Go unit tests and/or Unity native tests). Update fixtures and expected values consistently; current native suite has 12 tests. Avoid adding frameworks/dependencies for simple logic.
- **Style:** Go uses stdlib + `eclipse/paho.mqtt.golang`; use `slog` structured logs, never log secrets/response bodies. C++ target is Arduino C++11 on ESP32-C3; keep `gobuddy_core` host-buildable with ArduinoJson available. Backup/error handling must preserve last good state.
- **MQTT payload/contract changes:** update `state.go`, `discovery.go`, backend tests, ESP32 `json_parse.*`, native tests, and README/AGENTS together.
- **Git:** `main` tracks `origin` (`https://github.com/kinonn/opencode-go-buddy.git`). Commit/push only when asked; keep history clean of real credentials/personal data.
