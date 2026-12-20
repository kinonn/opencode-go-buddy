# OpenCode Go Buddy

A standalone ESP32-C3 desk display for a single OpenCode Go subscriber, backed by a small Go service and plain LAN MQTT.

- **Page 1** shows the Go 5-hour, weekly and monthly allowance meters with percent used, reset countdowns and bars.
- **Page 2** shows current Go billing-period usage: UTC period dates plus **Cost**, exact **Requests**, and **Tokens**.
- **Page 3 (API key %)** shows the share of current-period usage by API key, five keys per page.
- A quick tap on the TTP223 touch sensor cycles Page 1 → 2 → API key % → 1. On the API key % screen, taps advance through further key pages before returning to Page 1.
- The **ESP32 is MQTT-only**: it stores Wi-Fi + MQTT broker settings, subscribes to retained state/status topics, and has no OpenCode API keys or HTTPS client.
- The **Go backend container** polls OpenCode, normalizes the data, publishes retained MQTT state only when it changes, exposes Home Assistant MQTT Discovery, and serves `/healthz`.

```text
OpenCode Go/Console APIs
        │  poll every 60 s / 300 s by default, never during the daily pause
        ▼
Go backend (Docker) ── normalize ── compare canonical state
        │                              │
        │ state only when changed      ├─ status + availability on transitions
        ▼                              ▼
MQTT broker (plain LAN 1883, no auth)
  ├── ESP32-C3 OLED (Wi-Fi + MQTT only)
  └── Home Assistant (MQTT Discovery, status, controls)
```

| Page 1 (default) | Page 2 | Page 3 |
|---|---|---|
| `5-hour  12%     4h49m` + bar | `Period  DEC 9 - JAN 9` | `Dev Laptop 50% $10.00` |
| `Weekly  34%     1d12h` + bar | `Cost           $12.34` | `QA Runner  30%  $6.00` |
| `Monthly 56%    20d17h` + bar | `Requests         4321` | `Tablet     15%  $3.00` |
|  | `Tokens           5.7M` | `ops: ci ag  5%  $1.00` |

The OLED is 128×64 monochrome with a 5×7 pixel font (21 columns), so the pages are compact adaptations of the wider Console screens.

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
| MQTT broker + Docker host | Same broker as Home Assistant (port 1883, no auth) |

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

## Keys you need (backend only)

The backend needs two separate **personal** OpenCode API keys in the same workspace. They live only in `backend/.env` (environment variables `GO_KEY` and `CONSOLE_KEY`) and are never sent to the ESP32, MQTT, or logs.

| Key | Used for | Permissions |
|---|---|---|
| **Go API key** (`GO_KEY`) | `GET /inference/go/v1/usage` | **Models: Read** only |
| **Console API key** (`CONSOLE_KEY`) | identity + billing-period usage summary + API-key usage share | **Usage: Read** only |

Permission labels in the Console have changed over time: **Restricted** was previously called **Custom**. Match by resource and level. Use personal keys for both. The Console key must be personal because the usage queries are member-scoped in the summary and reject service-account keys (`/api/v2/me` returns `credential.kind != personal_key`).

### 1. Create the Go API key

1. Sign in at [opencode.ai/console](https://opencode.ai/console) and select the workspace with your active **Go** or **Go Plus** subscription. (On Go Teams, any member's personal key in that workspace works.)
2. Open **Account** → **Personal API keys** → **Add API key** (some UI versions label the menu **API keys**).
3. Set:
   - **Workspace:** the workspace with the Go subscription.
   - **Key name:** for example `Go Buddy - Go usage`.
   - **Expiration:** a bounded lifetime you are comfortable with. When it expires, page 1 shows `GO KEY ERROR`; update `GO_KEY` and restart the backend container.
   - **Permissions:** **Restricted** (older label **Custom**), with **Models: Read** and every other resource set to None.
4. Do not use **Models only**, **All**/**Full access**, or **Read only**: those allow model calls or read every resource. If `Models: Read` is rejected, create a dedicated key with **Models: Request** instead of jumping to full access.
5. Copy the key (`oc_sk_...`) to a password manager and put it in `backend/.env` as `GO_KEY`. Never paste it in chat, screenshots, or source control.
6. Verify it locally:

   ```powershell
   $env:GO_KEY = "oc_sk_..."
   curl.exe -sS -i https://opencode.ai/inference/go/v1/usage `
     -H "Authorization: Bearer $env:GO_KEY" `
     -H "Accept: application/json"
   Remove-Item Env:GO_KEY
   ```

   Expected: **HTTP 200** with `usage.rolling`, `usage.weekly` and `usage.monthly`.
   - **401:** missing, invalid, revoked or expired key.
   - **403 `EntitlementError`:** the key's workspace has no active Go subscription.

### 2. Create the Console API key

1. In the same Console, go to **Account** → **Personal API keys** → **Add API key**.
2. Set:
   - **Workspace:** the same workspace that holds your Go subscription.
   - **Key name:** for example `Go Buddy - Console usage`.
   - **Expiration:** the same bounded lifetime choice.
   - **Permissions:** **Restricted** (older label **Custom**), with **Usage: Read**; set every other resource to None, including Models and Spend limits/Budgets.
3. Create it and copy it to `backend/.env` as `CONSOLE_KEY`. This must be a **personal** key, not a service-account key.
4. Optionally verify both keys together with the probe (it reads keys from environment only):

   ```powershell
   $env:GO_KEY = "oc_sk_..."        # Go key
   $env:CONSOLE_KEY = "oc_sk_..."   # Console key
   powershell -NoProfile -ExecutionPolicy Bypass -File tools\probe.ps1
   Remove-Item Env:GO_KEY, Env:CONSOLE_KEY
   ```

   Sections `[1]`–`[4]` should return HTTP 200 and match the Console current-period data.

When a key expires or is revoked, only the affected screen shows `GO KEY ERROR` or `CONSOLE KEY ERROR` with `CHECK BACKEND`. Update `backend/.env` and restart the backend; no ESP32 reconfiguration is needed.

## Backend (Go + Docker)

The backend is headless: MQTT + `GET /healthz` only, no web UI. It polls OpenCode every **60 s** (Go usage) and every **300 s** (Console identity once, then billing-period summary and API-key usage). Both intervals and the daily polling pause are editable from Home Assistant and persisted retained on the MQTT broker.

### Environment variables

Configure via `backend/.env` (copy `backend/.env.example`). Required variables are marked.

| Variable | Default | Purpose |
|---|---|---|
| `GO_KEY` | required | OpenCode Go API key |
| `CONSOLE_KEY` | required | OpenCode Console personal API key |
| `MQTT_URL` | required (example `tcp://mqtt.local:1883`) | Plain LAN broker URL, no auth |
| `MQTT_BASE_TOPIC` | `opencode-go-buddy` | Topic prefix; must match the ESP32 setup portal |
| `MQTT_DISCOVERY_PREFIX` | `homeassistant` | Home Assistant MQTT Discovery prefix |
| `MQTT_CLIENT_ID` | `opencode-go-buddy-backend` | MQTT client ID |
| `MQTT_NODE_ID` | `opencode_go_buddy` | Discovery node/device identifier prefix |
| `DEVICE_NAME` | `OpenCode Go Buddy` | Home Assistant device name |
| `TZ` | container local time (`UTC` in compose default) | IANA timezone for the daily pause; set in `.env` (for example `Europe/London`) |
| `GO_POLL_INTERVAL` | `60s` | Initial Go poll interval (`10s`–`1h`); editable in HA |
| `CONSOLE_POLL_INTERVAL` | `300s` | Initial Console poll interval (`10s`–`1h`); editable in HA |
| `PAUSE_START` | `00:00` | Initial daily pause start (`HH:MM`, local time); editable in HA |
| `PAUSE_END` | `09:00` | Initial daily pause end (`HH:MM`, local time); editable in HA |
| `LISTEN_ADDR` | `:8080` | Health server listen address |
| `OPENCODE_BASE_URL` | `https://opencode.ai` | API base URL (tests only) |

### Run

```powershell
cd backend
Copy-Item .env.example .env
# edit .env with your keys, broker IP, TZ and topic prefix
docker compose up -d --build
docker compose logs -f
```

Then check:

```powershell
curl.exe -sS http://localhost:8080/healthz
```

`/healthz` returns HTTP 200 with JSON like `{"status":"ok","mqtt_connected":true,"paused":false,"sources":{...}}` when connected to the broker. It returns HTTP 503 when the broker connection is down; source entries show `ok`, `stale` or `auth`, codes and last attempt/success times. During a polling pause `/healthz` reports `"paused":true`, still 200.

Run backend tests/build locally:

```powershell
cd backend
go test ./...
go vet ./...
go build .
```

### Polling, pause and runtime controls

- The **daily pause** defaults to `00:00`–`09:00` local time (`TZ`): start inclusive, end exclusive, crossing midnight supported, identical start/end disables the pause. **No OpenCode API requests** (Go, identity, summary or keys) are made during the pause. MQTT stays connected, retained state remains visible, and the pause itself never marks data stale or unavailable. When the pause ends, both sources poll immediately instead of waiting for an interval.
- At startup the backend loads retained `<base>/config`, `<base>/state` and `<base>/status` before its first poll. Restarting inside the pause keeps the last good state/status visible and does not call OpenCode.
- Home Assistant writes partial JSON patches to `<base>/config/set`; the backend validates them (intervals `10`–`3600` seconds, clock values, unknown fields rejected), publishes the new retained `<base>/config`, and applies changes immediately: interval changes trigger a fresh poll; pause changes stop or resume polling immediately. Invalid patches are rejected and the current config is republished retained so HA controls snap back. Edits survive container restarts via retained config.
- Poll failures keep the last good data. Transient failures set that source to `stale` and its availability topic to `offline`; auth failures (`401`/`403`, non-personal Console key) set `auth` with the HTTP code (`0` for a non-personal key) and `offline`. A transient failure does not clear an existing auth state. Successful polls restore `ok`/`online`.
- State is published **only when normalized data changes** (no poll timestamps/heartbeats). Status and availability are published on transitions. On every MQTT reconnect, discovery/config/status/state/availability snapshots are republished retained so a restarted broker/HA recovers.

## MQTT contract

Plain LAN MQTT on port 1883, no authentication, same broker as Home Assistant. Replace `<base>` with `MQTT_BASE_TOPIC` (default `opencode-go-buddy`).

| Topic | Retained | Payload |
|---|---|---|
| `<base>/state` | yes | Canonical normalized data JSON; published when changed |
| `<base>/status` | yes | `{"go":{"state":"ok\|stale\|auth","code":0},"stats":{...},"keys":{...}}` on transitions |
| `<base>/availability` | yes | `online` / `offline`; MQTT Last Will is retained `offline` |
| `<base>/availability/go` | yes | `online` / `offline` for Go usage |
| `<base>/availability/billing` | yes | `online` / `offline` for billing-period stats |
| `<base>/availability/keys` | yes | `online` / `offline` for API-key usage |
| `<base>/config` | yes | Effective runtime settings JSON (below) |
| `<base>/config/set` | no | Partial JSON patch sent by HA commands (below) |

State example (`<base>/state`):

```json
{
  "go": {
    "rolling": {"percent": 12, "resets_at": "2026-12-19T12:00:00Z"},
    "weekly": {"percent": 34, "resets_at": "2026-12-21T00:00:00Z"},
    "monthly": {"percent": 56, "resets_at": "2027-01-09T00:00:00Z"}
  },
  "billing": {
    "period_start": "2026-12-09T00:00:00Z",
    "period_reset": "2027-01-09T00:00:00Z",
    "cost_micro_cents": 1234000000,
    "requests": 4321,
    "tokens": 5678901
  },
  "api_keys": [
    {"name": "Dev Laptop", "share_percent": 50, "cost_micro_cents": 1000000000, "cost_usd": 10}
  ]
}
```

- Sections appear once their source has succeeded; absent sections mean "no data yet" or that source failed before first success. A successful empty key list publishes `"api_keys": []` (displayed as `NO API KEY USAGE`).
- Go percents are normalized 0–100, with `status == "rate-limited"` forced to 100; unknown statuses use the returned percent clamped. Billing period start is one calendar month before the Go monthly `resetsAt` (UTC, day clamped). Query dates are whole UTC days from period start through `min(today UTC, reset day − 1)`; summary includes legacy keys. API-key entries are sorted by cost descending, zero-cost keys omitted, shares rounded to nearest percent of total positive cost, names falling back to `serviceAccountName` then `Removed key`.
- Config JSON: `{"go_poll_interval_s":60,"console_poll_interval_s":300,"pause_start":"00:00:00","pause_end":"09:00:00"}`. Commands accept any subset, e.g. `{"go_poll_interval_s":30}`, `{"pause_start":"23:00","pause_end":"07:00"}`; clock fields accept `HH:MM` or `HH:MM:SS` and are stored normalized to `HH:MM:SS`.

## Home Assistant

With the MQTT integration connected to the same broker, the backend publishes retained MQTT Discovery configs under `<discovery_prefix>/...` grouped as one device (`DEVICE_NAME`, default `OpenCode Go Buddy`).

| Discovery object | Type | State / attributes |
|---|---|---|
| `go_5h_usage`, `go_weekly_usage`, `go_monthly_usage` | sensor % | `state_json.go.*.percent` |
| `go_5h_reset`, `go_weekly_reset`, `go_monthly_reset` | timestamp sensor | `state_json.go.*.resets_at` |
| `billing_cost` | monetary sensor (USD) | `cost_micro_cents / 100000000` |
| `billing_requests` | sensor | exact request count |
| `billing_tokens` | sensor | summed token count |
| `billing_period_start`, `billing_period_reset` | timestamp sensors | billing period timestamps |
| `api_keys` | sensor % | state = top key's share percent (`0` if none); attributes `top_key` and `keys` (full list of `{name, share_percent, cost_micro_cents, cost_usd}`) |
| `go_poll_interval`, `console_poll_interval` | number (`s`, 10–3600) | writes `<base>/config/set`, state from `<base>/config` |
| `pause_start`, `pause_end` | time (HA 2026.5+) | writes `<base>/config/set`, state from `<base>/config` |

- All sensors use availability mode `all` across the backend availability topic and their source topic (`go` / `billing` / `keys`). Backend crash (LWT), auth failure, or transient stale state marks the affected entities unavailable in HA. Controls only depend on the backend availability, so you can still adjust polling/pause during an OpenCode auth failure.
- `api_keys` attributes include the complete sorted keys list from state, e.g. `{"top_key":"Dev Laptop","keys":[{"name":"Dev Laptop","share_percent":50,"cost_micro_cents":1000000000,"cost_usd":10}, ...]}`.

## ESP32 firmware

The firmware is MQTT-only: `PubSubClient` over plain TCP 1883. It subscribes to `<base>/state`, `<base>/status`, `<base>/availability` (all retained), parses JSON with ArduinoJson, and redraws on updates. There is no HTTPS client, certificate, or API key on the device; first boot after upgrading removes legacy `gokey`/`ckey` entries from NVS.

### Build and flash

Prerequisites: PlatformIO Core (`pio`). Dependencies: Arduino framework for ESP32-C3, Adafruit SSD1306/GFX, ArduinoJson 7, PubSubClient 2.8, Unity for native tests.

```powershell
pio run -e esp32c3                      # build .pio/build/esp32c3/firmware.bin
pio run -e esp32c3 -t upload            # flash over USB (hold BOOT, tap RESET if needed)
pio device monitor -b 115200            # optional serial log (no API keys exist on device)
```

Optional clean start before flashing: `pio run -e esp32c3 -t erase` (this also clears Wi-Fi/MQTT configuration).

Native tests:

- `powershell -NoProfile -ExecutionPolicy Bypass -File tools\test-native.ps1` (MinGW toolchain as before; or `pio test -e native` if `gcc` is on PATH).
- Combined check: `powershell -NoProfile -ExecutionPolicy Bypass -File tools\verify.ps1` runs native tests and the ESP32-C3 build.

### First-time setup

1. Flash the firmware and power the board. With incomplete configuration the OLED shows the setup screen:
   ```
      GoBuddy Setup
   WiFi: GoBuddy-Setup
   Pass: gobuddy-setup
     192.168.4.1
   ```
2. Join **GoBuddy-Setup** (password `gobuddy-setup`); the captive portal opens or browse to `http://192.168.4.1`.
3. Enter:
   - Wi-Fi SSID and password (2.4 GHz; blank password keeps the old password when SSID is unchanged, otherwise means an open network),
   - **MQTT broker host** (IP or hostname; plain TCP, no auth),
   - **MQTT broker port** (default `1883`),
   - **MQTT topic prefix** (must match backend `MQTT_BASE_TOPIC`, default `opencode-go-buddy`).
   OpenCode keys are not entered on the device. Save; the device reboots and connects to MQTT.
4. Page 1 appears by default. Quick-tap cycles pages; taps on API key % advance subpages before returning to Page 1.

Re-opening setup: **hold the touch pad for 10 seconds** while running. The portal times out after 3 minutes and reboots. While the setup screen is open, release and hold again for 10 seconds to reboot immediately. Wi-Fi password, broker host, port and topic are validated; the Wi-Fi password is never rendered back into the HTML form (SSID, broker host, port and topic are prefilled).

### Touch gestures

| Gesture | Action |
|---|---|
| Press < 1 s, release | Next page on release (1 → 2 → API key % pages → 1) |
| Press 1 s to < 10 s | Ignored |
| Hold 10 s | Open setup portal immediately; releasing does not flip the page |
| On setup screen: fresh 10 s hold | Reboot immediately (release first if the setup-opening hold is still pressed) |

Input is debounced for 30 ms. Page 1 is selected on every boot.

### What the screens show

All dates, resets and month boundaries are **UTC**. Countdowns tick locally from the `resets_at` timestamps received over MQTT; state updates redraw immediately.

#### Page 1 — Go allowance

- `rolling` → `5-hour`, `weekly` → `Weekly`, `monthly` → `Monthly`; no header.
- Percent is **used** (0–100). Backend already treats `rate-limited` as 100%; unknown statuses clamp to 0–100.
- Countdowns are computed locally from each `resetsAt` and right-aligned without `in`: `20d17h`, `1d12h`, `4h49m`, `49m`, `<1m`, `now`. 100% uses a 4-column percent field so the countdown still fits within 21 columns.
- Bars fill by used fraction; 1% shows a visible one-pixel sliver.
- Sections start at the top with 9 px gaps between them (labels at `y = 0, 24, 48`; bars at `y = 9, 33, 57`).

#### Page 2 — Go billing-period usage

- Labels `Period`, `Cost`, `Requests`, `Tokens`, left-aligned; values right-justified to column 21.
- `Period  DEC 9 - JAN 9` uses UTC dates from billing `period_start`/`period_reset`; if too wide to leave a space after `Period`, the ` - ` separator compacts to `-`.
- `Cost` is `cost_micro_cents / 100,000,000` (USD), adapting from full cents to whole dollars to compact when wide.
- `Requests` is the exact integer up to 12 digits, then compact; `Tokens` is the summed token count in compact form.
- `<$0.01` is shown for positive sub-cent costs.

#### Page 3 — API key % usage share

- Five rows per page, sorted by cost descending across all keys; each row is `name share% cost` in 21 columns.
- Key names up to 10 characters; share is the key's share of total positive key cost rounded to nearest percent; cost uses a 6-character field (full cents up to `$99.99`, then whole dollars/compact). Example: `Dev Laptop 50% $10.00`.
- Zero-cost keys are omitted by the backend. More than five keys paginate: tapping advances to the next page; after the last page the next tap returns to Page 1. Shares use the total across all keys, not just the current page.
- If refreshed keys shrink the page count while a later page is open, the page index is clamped to the new last page.
- With no positive usage the screen shows `NO API KEY USAGE` on one page.
- Rows start at the top with 5 px blank space between lines (13 px line pitch).

### Link states, auth errors, staleness

- The backend status JSON drives per-page error state:
  - `go == auth` replaces Page 1 with `GO KEY ERROR`, the HTTP code (or `USE GO KEY` when code is 0), and `CHECK BACKEND`. `stats == auth`/`keys == auth` do the same with `CONSOLE KEY ERROR` on pages 2/3 (`USE PERSONAL KEY` when code is 0). The other pages remain usable.
  - `stale` or `auth` for a source marks retained data pages with the 3×3 stale marker at bottom-right. If no data has arrived yet, messages remain `NO GO DATA YET\nRETRYING...` (Page 1) or `CONSOLE DATA\nUNAVAILABLE` (pages 2/3).
  - Backend LWT `offline` (or MQTT/Wi-Fi loss) marks all data stale; auth screens take precedence. With no data, Page 1 shows `BACKEND OFFLINE\nHOLD 10S TO SET UP\nRETRYING...` (backend offline while MQTT up) or link messages (`WIFI LOST...`, `MQTT OFFLINE...`, `CONNECTING WIFI...`, `SYNCING TIME...`, `FETCHING DATA...`).
- During a backend polling pause there are no status changes to stale; retained state stays fresh on screen and in HA. MQTT reconnects resubscribe and receive retained state/status/availability.
- The ESP32 buffer for MQTT payloads is 8192 bytes, enough for typical API-key lists; extremely large key lists could exceed it (the backend retains full state, but the device would ignore that message).

## Verification status

Automated checks performed in this repo:

- Backend Go unit tests (`cd backend; go test ./...`): PASS for config parsing/env/pause windows, OpenCode normalization/error classification, state/status JSON and change tracker, and 16 Home Assistant discovery payloads; `go vet ./...` clean.
- Backend end-to-end check (temporary harness with an embedded MQTT broker + mock OpenCode server): PASS — retained state/status/config, 16 discovery configs, healthz, unchanged polls do not republish, pause makes zero API requests while retained state stays visible and status ok, unpause polls immediately, invalid config is rejected, restart inside pause reloads retained config/state/status without API calls, Go auth sets `auth`/offline while preserving state and recovers to `ok`/online, LWT publishes retained `offline`, and logs contain no API keys.
- ESP32 native tests (`tools\test-native.ps1`): 11 tests PASS — UTC/time labels, countdown/money/compact formats, exact 21-column screen lines including API key paging/rounding, MQTT state/status JSON parsing (partial/unknown/invalid payloads), touch timing, setup form merge/validation/escape.
- ESP32-C3 firmware build (`pio run -e esp32c3`): SUCCESS — RAM 12.4% (40,708 / 327,680 bytes), Flash 66.6% (873,252 / 1,310,720 bytes), with PubSubClient 2.8.0.
- Flashed over USB to the connected ESP32-C3: boot serial shows `[boot] incomplete configuration; opening setup portal` (expected until Wi-Fi + MQTT settings are entered through the new portal).
- Docker verification locally: `docker build -t opencode-go-buddy-backend:test backend` SUCCESS, `docker compose config --quiet` valid, container smoke test served `/healthz` (503 while broker unreachable, correct JSON and structured logs).

Pending user-side checks (not run in this environment):

| Check | Status |
|---|---|
| `docker compose up -d --build` in `backend/` against your real MQTT broker + keys and confirm HA discovers the device/entities | Awaiting user run |
| Confirm HA time entities require HA 2026.5+ and edit intervals/pause window from HA | Awaiting user run |
| Enter Wi-Fi + MQTT broker settings in the ESP32 setup portal; verify screens against live backend/MQTT data | Awaiting user run |
| Tap/API key paging, stale/auth screens, backend LWT offline marking stale, pause behavior on the physical OLED | Awaiting user run |

## Troubleshooting

| Symptom | What to check |
|---|---|
| Screen stays blank | Wiring on GPIO 8/9, OLED address `0x3C`, 3.3 V supply, USB cable/port. |
| Screen is mirrored or offset | Module may be SH1106/SH1107 rather than SSD1306; this firmware targets SSD1306 128×64 at `0x3C`. |
| Setup AP not visible | Hold touch 10 s; confirm TTP223 VCC/GND/signal on GPIO 7 and momentary active-high mode. |
| Screen shows `MQTT OFFLINE ...` or `WIFI LOST ...` | Check Wi-Fi signal and the setup portal's broker host/port (plain TCP 1883), broker firewall, and that the broker is running. |
| Screen shows `BACKEND OFFLINE ...` | Broker is up but backend availability is `offline`; check `docker compose ps`, `docker compose logs`, and `/healthz`. |
| `GO KEY ERROR` / `CONSOLE KEY ERROR` with `CHECK BACKEND` | The key in `backend/.env` is invalid/expired/lacks permission (HTTP code shown), or a service-account Console key was used (`USE PERSONAL KEY`). Verify keys with `tools\probe.ps1`, update `backend/.env`, restart the container. |
| Page shows stale marker / HA entities unavailable | Check `/healthz` source state (`stale`/`auth`). `stale` means a transient poll failure or backend offline; last good data is retained. Auth code points to key/permission. |
| Backend does not connect to broker | `MQTT_URL` must include scheme and port, e.g. `tcp://mqtt.local:1883`; in Docker on Linux `127.0.0.1` is the container itself, use the broker's LAN IP/hostname. No username/password is used. |
| `/healthz` returns 503 | Backend cannot reach/keep the MQTT connection; response JSON shows `mqtt_connected:false`. |
| HA controls missing or not editable | Time entities require HA 2026.5+; check MQTT discovery prefix is `homeassistant` and backend logs show discovery publishes. Invalid numbers/times are rejected and the retained config is republished. |
| Page 3 split across pages or differs from Console | Backend mirrors Console's current Go billing-period query; view `/usage/team?range=period&view=keys` with the same period. Zero-cost keys are omitted; names over 10 chars are truncated on the OLED; tap to advance pages. |
| Values look frozen during morning hours | Default polling pause is `00:00`–`09:00` local `TZ`. Change `pause_start`/`pause_end` in HA or disable with equal values; during pause no API calls are made and data is not stale. |
| Pause occurs at the wrong local time | Set `TZ` to your IANA timezone in `backend/.env` and restart (for example `Europe/London`); compose defaults to `UTC` if unset. |
| Time entities unavailable / HA shows old discovery | Delete retained discovery configs or restart backend; backend republishes all discovery/config/status/state on every MQTT connect. |

## Limits and security

- **Keys only in backend**: `GO_KEY` and `CONSOLE_KEY` are environment variables in the container; they are not logged, published, or stored on the ESP32. Older firmware NVS keys are removed on boot. Protect `backend/.env` and rotate keys if the Docker host is compromised.
- **Plain MQTT, no auth**: by explicit choice the broker is plain TCP 1883 without TLS or authentication. Usage data, API-key names/costs, and the `<base>/config/set` controls are visible/modifiable by anyone on the LAN. Use a trusted LAN/VLAN or firewall the broker; add broker auth/TLS later if needed (then update backend URL and ESP32 transport accordingly).
- **Unauthenticated runtime controls**: any client on the broker can publish `<base>/config/set`; values are validated and bounded (intervals 10–3600 s, clock strings, booleans none), but LAN clients can change polling cadence or pause windows.
- **Setup portal**: 10 s hold opens the WPA2 setup AP with a fixed password shown on the OLED/README; anyone with physical access can reconfigure Wi-Fi/MQTT. Wi-Fi password is stored plaintext in NVS; no API keys are stored. Flash encryption is not enabled.
- **MQTT payload size**: ESP32 PubSubClient buffer is 8192 bytes; very large API-key lists may exceed it even though the backend state is retained in full.
- **Polling rate**: Go and Console intervals minimum 10 s, maximum 3600 s; default 60 s/300 s. Pause window suppresses API calls; no webhook/change API is available from OpenCode, so data freshness is bounded by these intervals.
- **UTC data**: dates, resets, countdowns and billing-period query days are UTC; only the pause window uses the configured local timezone.
- **Internal usage endpoints**: `/console/api/usage/summary` and `/console/api/usage/keys` are internal/undocumented and may change. The backend keeps last good state and marks the affected source `stale` or `auth` instead of inventing numbers.
- **No OTA, battery, LED, audio visualizer, games or clock animations**. Flashing and updates are over USB.
- **Blocking MQTT connect**: `PubSubClient::connect` may block for a few seconds when the broker is unreachable; a tap entirely inside that window can be missed (marked with `# ponytail:` in `src/main.cpp`).

## Project layout

```
backend/                    Go MQTT backend + Dockerfile + compose.yaml + tests
  config.go                 Settings, pause windows, env/patch parsing
  opencode.go               OpenCode API client + normalization
  state.go                  Canonical state/status JSON + change tracker
  discovery.go              Home Assistant MQTT Discovery definitions
  main.go                   MQTT loop, polling scheduler, /healthz, config controls
src/                        ESP32-C3 firmware (MQTT client, portal, UI, config, touch)
lib/gobuddy_core/           pure host-testable logic (format, JSON state/status parse, touch, setup form, time)
test/test_core/             Unity native tests
tools/probe.ps1             live OpenCode API probe (keys from environment only)
tools/test-native.ps1       native tests via MinGW toolchain on Windows
tools/verify.ps1            native tests + ESP32-C3 build
docs/superpowers/           historical design and implementation plan for the earlier direct-HTTPS firmware
```

## Credits

- Hardware design and enclosure: Keralots, [3€ Super simple PC monitoring/clock OLED 0.96"](https://makerworld.com/en/models/2051935) and [SmallOLED-PCMonitor](https://github.com/Keralots/SmallOLED-PCMonitor).
- This firmware/backend is an independent project, not affiliated with or endorsed by OpenCode/Anomaly or the hardware design's author.
