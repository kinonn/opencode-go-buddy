# OpenCode Go Buddy

A ESP32-C3 desk display for a single OpenCode Go subscriber, backed by a small Go service over MQTT with Home Assistant MQTT Discovery support.

- **Page 1**: Go 5-hour, weekly and monthly allowance meters with percent used, reset countdowns and bars.
- **Page 2**: current Go billing-period usage: UTC period dates, **Cost**, exact **Requests**, and **Tokens**.
- **Page 3**: API-key share of current-period usage, five keys per page.
- **Page 4**: API-key share of current-period tokens, five keys per page.
- A quick tap on the TTP223 touch sensor cycles pages; on Pages 3 and 4 taps advance through key pages before moving on (Page 4 returns to Page 1). Holding the sensor for 2 seconds, or leaving it idle for 10 minutes with no new MQTT message or tap, shows an animated robo-eyes screen saver, exited by a tap or any incoming MQTT message.
- The **ESP32 is MQTT-only**: it stores only Wi-Fi and MQTT broker settings, with no OpenCode API keys or HTTPS client.
- The **Go backend container** polls OpenCode, normalizes the data, publishes retained MQTT state only when it changes, exposes Home Assistant MQTT Discovery, and serves `/healthz`.

```text
OpenCode Go/Console APIs
        │  polls (default 60 s Go / 300 s Console; never during the daily pause)
        ▼
Go backend (Docker) ── normalize ── compare canonical state
        │                              │
        │ state only when changed      ├─ status + availability on transitions
        ▼                              ▼
MQTT broker (plain LAN 1883, no auth)
  ├── ESP32-C3 OLED (Wi-Fi + MQTT only)
  └── Home Assistant (MQTT Discovery, status, controls)
```

| Page 1 (default) | Page 2 | Page 3 | Page 4 |
|---|---|---|---|
| `5-hour  12%     4h49m` + bar | `Period  DEC 9 - JAN 9` | `Dev Laptop 50% $10.00` | `Dev Laptop 50%  50.0M` |
| `Weekly  34%     1d12h` + bar | `Cost           $12.34` | `QA Runner  30%  $6.00` | `QA Runner  30%  30.0M` |
| `Monthly 56%    20d17h` + bar | `Requests         4321` | `Tablet     15%  $3.00` | `Tablet     15%  15.0M` |
|  | `Tokens           5.7M` | `ops: ci ag  5%  $1.00` | `ops: ci ag  5%   5.0M` |

The OLED is a 128×64 monochrome display with a 21×8 character grid.

## Quick start

Prerequisites: a plain MQTT broker on port 1883, Docker with Compose, and PlatformIO Core. Home Assistant is optional but recommended.

1. **Start the backend** (details in [Backend configuration](#backend-configuration)):

   ```powershell
   cd backend
   Copy-Item .env.example .env
   # edit .env with your OpenCode keys, broker address and local timezone
   docker compose up -d --build
   docker compose logs -f
   ```

   Health check: `http://<backend-host>:4000/healthz` (Compose and `.env.example` use port `4000`).

2. **Flash the ESP32** and complete [Setup](#setup) with Wi-Fi and MQTT broker settings.
3. **Home Assistant** discovers the device automatically over MQTT Discovery once the backend connects to the broker.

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

- Leave the TTP223 jumpers in default momentary, active-high mode; toggle mode breaks tap/hold.
- Some ESP32-C3 SuperMini boards have an LED on GPIO 8 that may glow faintly during I²C traffic (cosmetic).
- Use a 2.4 GHz Wi-Fi network; the ESP32-C3 has no 5 GHz radio.

## API keys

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

## Backend configuration

The backend is headless: MQTT plus `GET /healthz`, no web UI. Defaults are a 60 s Go poll, a 300 s Console poll (identity once, then billing-period summary and API-key usage), and a daily `00:00`–`09:00` local-time pause.

### Environment variables

Copy `backend/.env.example` to `backend/.env` and adjust. Required variables are marked.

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
| `TZ` | container local time (`UTC` if compose `TZ` is unset; `.env.example` uses `Asia/Singapore`) | IANA timezone for the daily pause |
| `GO_POLL_INTERVAL` | `60s` (`backend/.env.example` uses `300s`) | Initial Go poll interval (`10s`–`1h`); editable in HA |
| `CONSOLE_POLL_INTERVAL` | `300s` | Initial Console poll interval (`10s`–`1h`); editable in HA |
| `PAUSE_START` | `00:00` | Initial daily pause start (`HH:MM`, local time); editable in HA |
| `PAUSE_END` | `09:00` | Initial daily pause end (`HH:MM`, local time); editable in HA |
| `LISTEN_ADDR` | `:4000` in Compose and `.env.example` (`:8080` if unset) | Health server listen address |
| `OPENCODE_BASE_URL` | `https://opencode.ai` | API base URL (tests only) |

If you change `LISTEN_ADDR`, update the Compose port mapping and healthcheck URL to match. `/healthz` returns HTTP 200 when MQTT is connected (JSON with `status`, `mqtt_connected`, `paused`, and per-source `state/code/last_attempt/last_success`), or HTTP 503 when the broker connection is down. During a pause it reports `"paused":true` and still returns 200.

### Polling, pause and controls

- **Daily pause:** `00:00`–`09:00` local `TZ` by default; start inclusive, end exclusive, cross-midnight supported, equal start/end disables it. No OpenCode requests are made during the pause; MQTT stays connected, retained state remains visible, and the pause never marks data stale. Polling resumes immediately when the pause ends.
- **Startup:** retained `<base>/config`, `<base>/state` and `<base>/status` are loaded before the first poll, so restarts inside a pause keep last good state/status without calling OpenCode.
- **Home Assistant controls:** partial JSON patches sent to `<base>/config/set` are validated (intervals `10`–`3600` s, clock values, known fields only) and published retained to `<base>/config`. Valid changes apply immediately (interval changes trigger a poll; pause changes stop or resume polling). Invalid patches are rejected and the current config republished. Edits survive container restarts via retained config.
- **Failures and publishing:** last good data is kept. Transient failures set a source to `stale` and its availability to `offline`; auth failures (`401`/`403`, or a non-personal Console key) set `auth` with the HTTP code (`0` for non-personal) and `offline`; a transient retry does not clear existing auth. State is published only when normalized data changes; status and availability publish on transitions; all snapshots are republished on MQTT reconnect.

### MQTT topics

Plain LAN MQTT on port 1883, no authentication, same broker as Home Assistant. Replace `<base>` with `MQTT_BASE_TOPIC` (default `opencode-go-buddy`).

| Topic | Retained | Payload |
|---|---|---|
| `<base>/state` | yes | Canonical normalized data JSON; published when changed |
| `<base>/status` | yes | `{"go":{"state":"ok\|stale\|auth","code":0},"stats":{...},"keys":{...}}` |
| `<base>/availability` | yes | `online` / `offline`; MQTT Last Will is retained `offline` |
| `<base>/availability/{go,billing,keys}` | yes | Per-source `online` / `offline` |
| `<base>/config` | yes | Effective runtime settings JSON |
| `<base>/config/set` | no | Partial JSON patch sent by HA commands |

State payload: `go` has `rolling`/`weekly`/`monthly` `{percent, resets_at}`; `billing` has `{period_start, period_reset, cost_micro_cents, requests, tokens}`; `api_keys` is a cost-descending list of `{name, share_percent, cost_micro_cents, cost_usd, tokens}` (`share_percent` is the key's share of positive key cost; keys with neither cost nor tokens are omitted). Sections are omitted until their source succeeds; an empty successful key list is `"api_keys": []` (`NO API KEY USAGE`).

Config payload: `{"go_poll_interval_s":60,"console_poll_interval_s":300,"pause_start":"00:00:00","pause_end":"09:00:00"}`. Commands accept any subset, e.g. `{"go_poll_interval_s":30}` or `{"pause_start":"23:00","pause_end":"07:00"}`; clocks accept `HH:MM` or `HH:MM:SS` and are stored as `HH:MM:SS`.

### Home Assistant

With the MQTT integration connected to the same broker, the backend publishes retained MQTT Discovery configs grouped as one device (`DEVICE_NAME`, default `OpenCode Go Buddy`).

| Discovery object | Type | State / attributes |
|---|---|---|
| `go_5h_usage`, `go_weekly_usage`, `go_monthly_usage` | sensor % | `state_json.go.*.percent` |
| `go_5h_reset`, `go_weekly_reset`, `go_monthly_reset` | timestamp sensor | `state_json.go.*.resets_at` |
| `billing_cost` | monetary sensor (USD) | `cost_micro_cents / 100000000` |
| `billing_requests`, `billing_tokens` | sensors | Exact request count; summed token count |
| `billing_period_start`, `billing_period_reset` | timestamp sensors | Billing period timestamps |
| `api_keys` | sensor % | Top key's share (`0` if none); attributes `top_key` and `keys` |
| `go_poll_interval`, `console_poll_interval` | number (`s`, 10–3600) | Writes `<base>/config/set`; state from `<base>/config` |
| `pause_start`, `pause_end` | time (HA 2026.5+) | Writes `<base>/config/set`; state from `<base>/config` |

Sensors use availability mode `all` across backend availability and their source availability. Backend crash (LWT), auth failure, or stale state marks affected entities unavailable; controls depend only on backend availability.

## ESP32 firmware

The firmware uses `PubSubClient` over plain MQTT 1883 and advertises DHCP hostname `gobuddy-<chip-id>`. It subscribes to `<base>/state`, `<base>/status` and `<base>/availability`, parses JSON with ArduinoJson, and redraws on updates. The screen-saver animation uses BoopFace Embedded 0.2.3 (MIT). There is no HTTPS client, certificate, or API key on the device; first boot after upgrading removes legacy `gokey`/`ckey` entries from NVS.

### Build and flash

```powershell
pio run -e esp32c3                      # build .pio/build/esp32c3/firmware.bin
pio run -e esp32c3 -t upload            # flash over USB (hold BOOT, tap RESET if needed)
pio device monitor -b 115200            # optional serial log
```

Optional clean start before flashing: `pio run -e esp32c3 -t erase` (also clears Wi-Fi/MQTT configuration).

### Setup

1. On a board with incomplete configuration the OLED shows:
   ```
      GoBuddy Setup
   WiFi: GoBuddy-Setup
   Pass: gobuddy-setup
     192.168.4.1
   ```
2. Join **GoBuddy-Setup** (password `gobuddy-setup`) and open `http://192.168.4.1` if the captive portal does not open automatically.
3. Enter Wi-Fi SSID/password (2.4 GHz; blank password keeps the existing password when SSID is unchanged, otherwise means an open network), **MQTT broker host** (IP or hostname only, no scheme or port), **MQTT broker port** (default `1883`), and **MQTT topic prefix** (must match backend `MQTT_BASE_TOPIC`). OpenCode keys are not entered on the device. Save; the device reboots and connects to MQTT.
4. Hold the touch pad for **10 seconds** to reopen setup while running. The portal times out after 3 minutes and reboots; release and hold for another 10 seconds while on the setup screen to reboot immediately. The Wi-Fi password is never rendered back into the HTML form; SSID, broker host, port and topic are prefilled.

### Touch gestures

| Gesture | Action |
|---|---|
| Press < 1 s, release | Exit screen saver without changing page; otherwise next page on release (1 → 2 → API key % pages → API key token pages → 1) |
| Press 1 s to < 2 s | Ignored |
| Hold 2 s | Enter robo-eyes screen saver; releasing does not flip the page |
| Hold 10 s | Open setup portal immediately; continuing a 2 s hold reaches setup |
| On setup screen: fresh 10 s hold | Reboot immediately |

Input is debounced for 30 ms. Page 1 is selected on every boot. If no new MQTT message or tap occurs for 10 minutes, the robo-eyes screen saver starts automatically.

### Screens and status

Dates, resets and month boundaries are **UTC**. Countdowns tick locally from received `resets_at` timestamps; MQTT updates redraw immediately.

- **Page 1:** `5-hour`, `Weekly`, `Monthly` with percent used, right-aligned countdowns (`20d17h`, `1d12h`, `4h49m`, `49m`, `<1m`, `now`), and bars filled by used fraction. `rate-limited` is shown as 100%.
- **Page 2:** `Period`, `Cost`, `Requests`, `Tokens`; `Period` shows UTC billing dates, `Cost` is USD with compact fallback, `Requests` is exact up to 12 digits then compact, and `Tokens` is compact. `<$0.01` shows for positive sub-cent costs.
- **Page 3:** five rows per page, sorted by cost descending, formatted as `name share% cost` in 21 columns. Names truncate to 10 characters, zero-cost keys are omitted, and shares use total positive key cost. Taps advance through key pages then move to Page 4; no usage shows `NO API KEY USAGE`.
- **Page 4:** five rows per page, sorted by tokens descending, formatted as `name share% tokens` in 21 columns. Names truncate to 10 characters, zero-token keys are omitted, tokens use compact values to one decimal place (e.g. `50.0M`) in the 6-character value field, and shares use total positive key tokens. Taps advance through key pages then return to Page 1; no usage shows `NO API KEY USAGE`.
- **Screen saver:** holding touch for 2 seconds, or 10 minutes without a new MQTT message or tap, shows a randomly chosen BoopFace expression at 25 fps, switching to a new random expression every 5–10 seconds (one-shot expressions return to idle gaze/blink when finished). A tap exits to the same page without paging; any incoming MQTT state/status/availability message also exits. Holding through to 10 seconds still opens setup.
- **Auth errors:** `GO KEY ERROR` (Page 1) or `CONSOLE KEY ERROR` (Pages 2/3/4), with HTTP code or `USE GO KEY`/`USE PERSONAL KEY` and `CHECK BACKEND`; other pages remain usable.
- **Staleness/offline:** `stale` or `auth` marks retained data with a 3×3 bottom-right dot. With no data, messages are `NO GO DATA YET\nRETRYING...` (Page 1) or `CONSOLE DATA\nUNAVAILABLE` (Pages 2/3/4). Backend LWT `offline` or MQTT/Wi-Fi loss marks all data stale; auth screens take precedence. MQTT reconnects resubscribe and receive retained messages.

## Development

```powershell
cd backend
go test ./...
go vet ./...
go build .

cd ..
pio run -e esp32c3
powershell -NoProfile -ExecutionPolicy Bypass -File tools\test-native.ps1
```

`tools\test-native.ps1` uses PlatformIO's MinGW toolchain on Windows (on other systems use `pio test -e native`); `tools\verify.ps1` runs native tests and the ESP32-C3 build.

Project layout:

```
backend/                    Go MQTT backend, Dockerfile, compose.yaml, tests
src/                        ESP32-C3 firmware (MQTT client, portal, UI, config, touch)
lib/gobuddy_core/           pure host-testable logic (format, JSON parse, touch, setup form, time)
test/test_core/             Unity native tests
tools/probe.ps1             live OpenCode API probe (keys from environment only)
tools/test-native.ps1       native tests via PlatformIO/MinGW on Windows
tools/verify.ps1            native tests + ESP32-C3 build
```

## Troubleshooting

| Symptom | What to check |
|---|---|
| No data, backend logs `polling paused` | Inside the daily pause window. Set `TZ` to your local IANA zone in `backend/.env` and restart, or change/disable `pause_start`/`pause_end` from Home Assistant. |
| Backend does not connect to broker | `MQTT_URL` needs scheme and port, e.g. `tcp://192.168.1.10:1883`; inside a container `127.0.0.1` is the container itself. No username/password is used. |
| `/healthz` returns 503 or `BACKEND OFFLINE` on screen | Backend cannot reach MQTT; check `docker compose ps`, `docker compose logs`, and the health JSON. |
| `MQTT OFFLINE` / `WIFI LOST` on screen | Check Wi-Fi signal and the setup portal's broker host/port (plain TCP 1883, host and port in separate fields), broker firewall, and broker status. |
| `GO KEY ERROR` / `CONSOLE KEY ERROR` | A key in `backend/.env` is invalid, expired or lacks permission (HTTP code shown), or a service-account Console key was used (`USE PERSONAL KEY`). Verify with `tools\probe.ps1`, update `.env`, restart the container. |
| Stale marker / HA entities unavailable | Check `/healthz` source states. `stale` means a transient failure or backend offline; `auth` points to key permissions. |
| HA controls missing or not editable | Time entities require HA 2026.5+; check discovery prefix is `homeassistant` and backend logs show discovery publishes. Invalid values are rejected and retained config republished. |
| Setup portal problems | Hold touch 10 s to reopen; join `GoBuddy-Setup` and browse to `http://192.168.4.1`. Enter broker host and port in separate fields. Portal times out after 3 minutes. |
| Blank or mirrored screen | Check wiring on GPIO 8/9 and 3.3 V; firmware targets SSD1306 128×64 at `0x3C` (not SH1106/SH1107). |

## Security and limits

- **API keys stay in the backend:** `GO_KEY` and `CONSOLE_KEY` are container environment variables, never logged or published, and never stored on the ESP32. Protect `backend/.env`.
- **Plain MQTT, no auth:** broker is plain TCP 1883 without TLS or authentication. Usage data, API-key names/costs, and `<base>/config/set` controls are visible/modifiable by anyone on the LAN. Use a trusted network or firewall the broker; add broker auth/TLS later if needed and update both backend and ESP32 transports.
- **Unauthenticated controls:** any broker client can publish `<base>/config/set`; values are validated and bounded (intervals 10–3600 s, clock strings).
- **Setup portal:** a 10 s hold opens the WPA2 setup AP with a fixed password shown on the OLED; anyone with physical access can reconfigure Wi-Fi/MQTT. The Wi-Fi password is stored plaintext in NVS; flash encryption is not enabled. No API keys are stored on the device.
- **Payload size:** the ESP32 MQTT buffer is 8192 bytes; extremely large API-key lists could exceed it and be ignored by the device (the backend still retains full state).
- **Internal usage endpoints:** `/console/api/usage/summary` and `/console/api/usage/keys` are internal/undocumented and may change. The backend keeps last good state and reports `stale`/`auth` instead of inventing numbers.
- **UTC data:** dates, resets, countdowns and billing-period query days are UTC; only the pause window uses the configured local timezone.
- **No OTA:** flashing and updates are over USB.

## Credits

- Hardware design and enclosure: Keralots, [3€ Super simple PC monitoring/clock OLED 0.96"](https://makerworld.com/en/models/2051935) and [SmallOLED-PCMonitor](https://github.com/Keralots/SmallOLED-PCMonitor).
- This firmware/backend is an independent project, not affiliated with or endorsed by OpenCode/Anomaly or the hardware design's author.

## License

MIT — see [LICENSE](LICENSE).
