#include "ui.h"

#include <Adafruit_SSD1306.h>
#include <Arduino.h>
#include <BoopFace.h>
#include <Wire.h>

#include <algorithm>
#include <string>
#include <vector>

#include <gobuddy/format.h>

#include "setup_portal.h"

namespace {

constexpr uint8_t kOledAddress = 0x3C;
constexpr int kCharWidth = 6;
constexpr int kTopMargin = 4;
constexpr uint16_t kEyesWidth = 128;
constexpr uint16_t kEyesHeight = 64;
constexpr uint8_t kEyesMaxFps = 25;

Adafruit_SSD1306 display(128, 64, &Wire, -1);
boopface::Eyes eyes;
uint8_t eyesBuffer[((kEyesWidth + 7) / 8) * kEyesHeight];
bool eyesReady = false;
uint32_t nextEyesChangeMs = 0;

constexpr long kEyesMinChangeMs = 5000;
constexpr long kEyesMaxChangeMs = 10000;

void playRandomEyesAction(uint32_t nowMs) {
  const long count = static_cast<long>(boopface::Action::Count);
  long pick = random(count);
  if (pick == static_cast<long>(eyes.action())) {
    pick = (pick + 1 + random(count - 1)) % count;
  }
  eyes.play(static_cast<boopface::Action>(pick), nowMs);
  nextEyesChangeMs = nowMs + static_cast<uint32_t>(
      random(kEyesMinChangeMs, kEyesMaxChangeMs + 1));
}

void drawEyesFrame() {
  display.clearDisplay();
  display.drawBitmap(0, 0, eyes.data(), eyes.width(), eyes.height(), SSD1306_WHITE);
  display.display();
}

int clampPercent(const gobuddy::GoMeter& meter) {
  if (meter.limited) {
    return 100;
  }
  return std::max(0, std::min(100, meter.percent));
}

void beginFrame() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setTextWrap(false);
}

void endFrame() {
  display.display();
}

void drawLeft(const std::string& text, int y) {
  display.setCursor(1, y);
  display.print(text.c_str());
}

void drawCenteredBlock(const std::vector<std::string>& lines, int top, int spacing) {
  for (size_t i = 0; i < lines.size(); ++i) {
    const int width = static_cast<int>(lines[i].size()) * kCharWidth;
    const int x = std::max(0, (128 - width) / 2);
    display.setCursor(x, top + static_cast<int>(i) * spacing);
    display.print(lines[i].c_str());
  }
}

std::vector<std::string> splitMessage(const char* message) {
  std::vector<std::string> lines;
  if (message == nullptr) {
    return lines;
  }
  const std::string text(message);
  size_t start = 0;
  while (lines.size() < 3) {
    const size_t newline = text.find('\n', start);
    std::string line = newline == std::string::npos ? text.substr(start) : text.substr(start, newline - start);
    if (line.size() > gobuddy::kLineCols) {
      line.resize(gobuddy::kLineCols);
    }
    lines.push_back(line);
    if (newline == std::string::npos) {
      break;
    }
    start = newline + 1;
  }
  return lines;
}

void drawMessageBlock(const char* message) {
  const std::vector<std::string> lines = splitMessage(message);
  if (lines.empty()) {
    return;
  }
  const int spacing = 10;
  const int total = static_cast<int>(lines.size()) * spacing;
  const int top = std::max(0, (64 - total) / 2);
  drawCenteredBlock(lines, top, spacing);
}

void drawAuthError(bool goPage, int code) {
  std::vector<std::string> lines;
  lines.push_back(goPage ? "GO KEY ERROR" : "CONSOLE KEY ERROR");
  if (code > 0) {
    lines.push_back("HTTP " + std::to_string(code));
  } else {
    lines.push_back(goPage ? "USE GO KEY" : "USE PERSONAL KEY");
  }
  // Keys are configured in the backend container now.
  lines.push_back("CHECK BACKEND");
  drawCenteredBlock(lines, 14, 12);
}

// 1 px rounded outline with a solid inner fill. fraction is clamped to 0..1;
// any positive fraction shows at least one pixel of fill.
void drawBar(int x, int y, int w, int h, double fraction) {
  if (fraction < 0.0) {
    fraction = 0.0;
  }
  if (fraction > 1.0) {
    fraction = 1.0;
  }
  display.drawRoundRect(x, y, w, h, 2, SSD1306_WHITE);
  const int innerWidth = w - 4;
  const int innerHeight = h - 4;
  int fillWidth = static_cast<int>(fraction * innerWidth + 0.5);
  if (fraction > 0.0 && fillWidth == 0) {
    fillWidth = 1;
  }
  if (fillWidth > innerWidth) {
    fillWidth = innerWidth;
  }
  if (fillWidth > 0 && innerHeight > 0) {
    display.fillRect(x + 2, y + 2, fillWidth, innerHeight, SSD1306_WHITE);
  }
}

void drawStaleMarker() {
  display.fillRect(124, 60, 3, 3, SSD1306_WHITE);
}

}  // namespace

bool uiBegin() {
  Wire.begin(8, 9);
  Wire.setClock(400000);
  if (!display.begin(SSD1306_SWITCHCAPVCC, kOledAddress)) {
    return false;
  }
  display.setTextWrap(false);
  display.clearDisplay();
  display.display();
  return true;
}

void uiRenderGo(const GoView& view) {
  beginFrame();
  switch (view.kind) {
    case PageViewKind::Data: {
      const std::vector<std::string> lines = gobuddy::goLines(view.usage, view.nowEpoch);
      if (lines.size() >= 3) {
        constexpr int kSectionPitch = 22;
        drawLeft(lines[0], kTopMargin);
        drawBar(2, kTopMargin + 9, 124, 6, clampPercent(view.usage.rolling) / 100.0);
        drawLeft(lines[1], kTopMargin + kSectionPitch);
        drawBar(2, kTopMargin + kSectionPitch + 9, 124, 6,
                clampPercent(view.usage.weekly) / 100.0);
        drawLeft(lines[2], kTopMargin + 2 * kSectionPitch);
        drawBar(2, kTopMargin + 2 * kSectionPitch + 9, 124, 6,
                clampPercent(view.usage.monthly) / 100.0);
      }
      if (view.stale) {
        drawStaleMarker();
      }
      break;
    }
    case PageViewKind::AuthError:
      drawAuthError(true, view.authCode);
      break;
    case PageViewKind::Message:
      drawMessageBlock(view.message);
      break;
  }
  endFrame();
}

void uiRenderBilling(const BillingView& view) {
  beginFrame();
  switch (view.kind) {
    case PageViewKind::Data: {
      const std::vector<std::string> lines = gobuddy::billingLines(view.period, view.stats);
      if (lines.size() >= 4) {
        drawLeft(lines[0], kTopMargin);
        drawLeft(lines[1], kTopMargin + 15);
        drawLeft(lines[2], kTopMargin + 28);
        drawLeft(lines[3], kTopMargin + 41);
      }
      if (view.stale) {
        drawStaleMarker();
      }
      break;
    }
    case PageViewKind::AuthError:
      drawAuthError(false, view.authCode);
      break;
    case PageViewKind::Message:
      drawMessageBlock(view.message);
      break;
  }
  endFrame();
}

void uiRenderKeys(const KeysView& view) {
  beginFrame();
  switch (view.kind) {
    case PageViewKind::Data: {
      const std::vector<std::string> lines = view.tokens
          ? gobuddy::apiKeyTokenShareLines(view.keys, view.page)
          : gobuddy::apiKeyShareLines(view.keys, view.page);
      constexpr int kLinePitch = 13;  // 8 px text + 5 px gap
      for (size_t i = 0; i < lines.size() && i < 5; ++i) {
        drawLeft(lines[i], kTopMargin + static_cast<int>(i) * kLinePitch);
      }
      if (view.stale) {
        drawStaleMarker();
      }
      break;
    }
    case PageViewKind::AuthError:
      drawAuthError(false, view.authCode);
      break;
    case PageViewKind::Message:
      drawMessageBlock(view.message);
      break;
  }
  endFrame();
}

void uiShowSetup() {
  beginFrame();
  std::vector<std::string> lines;
  lines.push_back("GoBuddy Setup");
  lines.push_back(std::string("WiFi: ") + kSetupApSsid);
  lines.push_back(std::string("Pass: ") + kSetupApPassword);
  lines.push_back("192.168.4.1");
  drawCenteredBlock(lines, 8, 12);
  endFrame();
}

bool uiEnterEyes(uint32_t nowMs) {
  boopface::EyesConfig config;
  config.width = kEyesWidth;
  config.height = kEyesHeight;
  config.maxFps = kEyesMaxFps;
  if (!eyes.begin(config, eyesBuffer, sizeof eyesBuffer, nowMs)) {
    eyesReady = false;
    return false;
  }
  playRandomEyesAction(nowMs);
  eyesReady = true;
  if (eyes.update(nowMs)) {
    drawEyesFrame();
  }
  return true;
}

void uiRenderEyes(uint32_t nowMs) {
  if (!eyesReady) {
    return;
  }
  if (static_cast<int32_t>(nowMs - nextEyesChangeMs) >= 0) {
    playRandomEyesAction(nowMs);
  }
  if (eyes.update(nowMs)) {
    drawEyesFrame();
  }
}
