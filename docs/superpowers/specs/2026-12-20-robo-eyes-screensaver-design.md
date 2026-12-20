# Robo Eyes Screen Saver — Design

Date: 2026-12-20
Status: Approved

## Intent

Add an OLED screen-saver animation mode of animated robot eyes. Holding the touch sensor for 2 seconds enters the mode; a tap or any incoming MQTT message exits back to the previously displayed page without changing pages.

## Decisions

- **Library:** `cxlab/BoopFace@^0.2.3` (MIT) from the PlatformIO registry. It uses a caller-owned 128×64 1-bit buffer (1 KB) and existing Adafruit GFX/SSD1306 rendering. Chosen over FluxGarage RoboEyes (GPL-3.0) to keep the project MIT-compatible; IrisOLED was bitmap-flip only.
- **Entry gesture:** `TouchLogic` gains a `ScreenSaver` event at 2 s held. Existing `Tap` (<1 s), ignored 1–2 s release, and `OpenSetup` (10 s) remain; continuing to hold fires eyes at 2 s and setup at 10 s. Each hold event fires once per press.
- **Inactivity auto-entry:** If no new subscribed MQTT message and no touch `Tap` occurs for 10 minutes (`millis()` delta, wrap-safe), enter screen saver automatically. MQTT messages and taps reset the inactivity timestamp.
- **Exit:** Any tap while in screen-saver mode exits without changing pages; any MQTT message on `state`/`status`/`availability` exits automatically. The active page is unchanged.
- **Animation:** BoopFace `Idle` at 25 fps with default auto-blink and idle gaze enabled on the 128×64 SSD1306.

## Behavior sketch

- Normal page displayed → hold touch 2 s → two animated robot eyes.
- Normal page with no MQTT message/tap for 10 min → two animated robot eyes automatically.
- While eyes show: tap → same page returns; incoming MQTT update → same page returns with the new data.
- Hold touch 2 s then continue to 10 s → setup portal opens as before.
- Setup, auth-error, and message screens use the same rules: any screen can enter eyes; exit returns to that same view.

## Constraints

- ESP32 remains MQTT-only; no API keys, HTTPS, or backend changes.
- Keep existing touch timings/setup portal behavior intact.
- Buffer uses 1024 bytes of static RAM; BoopFace library must compile for ESP32-C3 with Arduino core C++11.
- Update native touch tests, README, and AGENTS.md.
