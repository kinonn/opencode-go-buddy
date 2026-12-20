#include <gobuddy/touch_logic.h>

namespace gobuddy {

TouchLogic::TouchLogic() : down_(false), screenSaverFired_(false), holdFired_(false), pressAt_(0) {}

TouchLogic::Event TouchLogic::update(bool pressed, uint32_t nowMs) {
  if (pressed) {
    if (!down_) {
      down_ = true;
      screenSaverFired_ = false;
      holdFired_ = false;
      pressAt_ = nowMs;
      return Event::None;
    }
    const uint32_t held = static_cast<uint32_t>(nowMs - pressAt_);
    if (!holdFired_ && held >= 10000u) {
      holdFired_ = true;
      screenSaverFired_ = true;
      return Event::OpenSetup;
    }
    if (!screenSaverFired_ && held >= 2000u) {
      screenSaverFired_ = true;
      return Event::ScreenSaver;
    }
    return Event::None;
  }

  if (down_) {
    const uint32_t duration = static_cast<uint32_t>(nowMs - pressAt_);
    down_ = false;
    const bool wasHold = holdFired_ || screenSaverFired_;
    holdFired_ = false;
    screenSaverFired_ = false;
    if (!wasHold && duration < 1000u) {
      return Event::Tap;
    }
  }
  return Event::None;
}

}  // namespace gobuddy
