# Robo Eyes Screen Saver Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [x]`) syntax for tracking.

**Goal:** Enter a BoopFace animated-eyes screen saver by holding touch 2 s, and exit on tap or any incoming MQTT message.

**Architecture:** Extend the pure `TouchLogic` state machine with a 2 s event. Add a small BoopFace adapter in `ui.cpp` using the existing SSD1306 display and a static 1024-byte bitmap buffer. `main.cpp` owns the screen-saver mode flag, exits it from touch/MQTT paths, and ticks the eyes animation while active.

**Tech Stack:** Arduino C++11, ESP32-C3, PlatformIO, Adafruit SSD1306/GFX (existing), `cxlab/BoopFace@^0.2.3` (MIT), Unity native tests.

**Spec:** `docs/superpowers/specs/2026-12-20-robo-eyes-screensaver-design.md`

## Global Constraints

- Keep ESP32 MQTT-only; no API keys/HTTPS/backend changes.
- Preserve Tap <1 s, ignored 1–2 s, OpenSetup 10 s, 30 ms debounce, and page cycle behavior.
- Screen saver exits on tap without changing page, and on any subscribed MQTT message.
- OLED is 128×64 SSD1306; BoopFace buffer is 1024 bytes, 25 fps, `Idle` with auto-blink/idle gaze.
- Update native tests, README, and AGENTS.md.

## Review Focus

- Touching/releasing after exactly 2 s when setup hold is not reached must not emit Tap or advance a page.
- Holding continuously past both thresholds must emit ScreenSaver once at 2 s and OpenSetup once at 10 s.
- MQTT callback arrival while in eyes mode must exit to the same page, not a changed page or stale animation frame.
- Re-entering eyes mode after exit must restart/continue rendering cleanly with no memory allocation.
- Build/flash size must remain within ESP32-C3 app partition and RAM limits.

---

### Task 1: TouchLogic 2 s screen-saver event

**Files:**
- Modify: `lib/gobuddy_core/src/gobuddy/touch_logic.h`
- Modify: `lib/gobuddy_core/src/gobuddy/touch_logic.cpp`
- Test: `test/test_core/test_core.cpp`

**Interfaces:**
- Produces: `TouchLogic::Event { None, Tap, ScreenSaver, OpenSetup }`; `ScreenSaver` emitted once at >=2000 ms while held; `OpenSetup` once at >=10000 ms.

- [x] **Step 1: Add failing tests** for 2 s threshold, once-per-press, release after 2 s not Tap, 1–2 s release ignored, and both events on continuous hold.
- [x] **Step 2: Run native tests** (`powershell -NoProfile -ExecutionPolicy Bypass -File tools\test-native.ps1`) and confirm failure.
- [x] **Step 3: Implement** `screenSaverFired_`; prioritize `OpenSetup` if a single update crosses both; release never emits Tap after either hold event.
- [x] **Step 4: Run native tests** and confirm all pass.
- [x] **Step 5: Commit** `feat: add 2-second touch hold event for screen saver`.

### Task 2: BoopFace UI adapter and main loop integration

**Files:**
- Modify: `platformio.ini`
- Modify: `src/ui.h`
- Modify: `src/ui.cpp`
- Modify: `src/main.cpp`

**Interfaces:**
- Consumes: `TouchLogic::Event::ScreenSaver`, `boopface::Eyes` (buffer 1024 bytes, `begin`, `play(Action::Idle, now)`, `update(now)`, `data`, `width`, `height`).
- Produces: `bool uiEnterEyes(uint32_t nowMs)` and `void uiRenderEyes(uint32_t nowMs)`.

- [x] **Step 1: Add dependency** `cxlab/BoopFace@^0.2.3` to `[env:esp32c3]` lib_deps.
- [x] **Step 2: Implement UI adapter**: static `boopface::Eyes` and `uint8_t` buffer `((128+7)/8)*64`; configure 128×64 at 25 fps; draw frames with `display.clearDisplay()`, `display.drawBitmap(0, 0, eyes.data(), 128, 64, SSD1306_WHITE)`, `display.display()`.
- [x] **Step 3: Integrate main loop**: add `bool screenSaver`; on `ScreenSaver` enter mode; on `Tap` while active exit without page change; set exit flag/dirty in `onMqttMessage` for any subscribed message; call `uiRenderEyes(ms)` while active instead of page redraw; preserve 10 s setup handling.
- [x] **Step 4: Run `tools\verify.ps1`** and confirm native tests + ESP32 build pass.
- [x] **Step 5: Commit** `feat: add RoboEyes screen saver mode`.

### Task 3: Documentation and hardware verification

**Files:**
- Modify: `README.md`
- Modify: `AGENTS.md`

- [x] **Step 1: Document** 2 s hold gesture, tap/MQTT exit, BoopFace MIT dependency, and idle animation behavior in README/AGENTS.
- [x] **Step 2: Flash to COM5** and verify serial/boot and device behavior.
- [x] **Step 3: Run `tools\verify.ps1`** and commit docs: `docs: document robo eyes screen saver`.
