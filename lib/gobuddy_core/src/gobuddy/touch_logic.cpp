#include <gobuddy/touch_logic.h>

namespace gobuddy {

TouchLogic::TouchLogic() : down_(false), holdFired_(false), pressAt_(0) {}

TouchLogic::Event TouchLogic::update(bool pressed, uint32_t nowMs) {
  if (pressed) {
    if (!down_) {
      down_ = true;
      holdFired_ = false;
      pressAt_ = nowMs;
      return Event::None;
    }
    if (!holdFired_ && static_cast<uint32_t>(nowMs - pressAt_) >= 10000u) {
      holdFired_ = true;
      return Event::OpenSetup;
    }
    return Event::None;
  }

  if (down_) {
    const uint32_t duration = static_cast<uint32_t>(nowMs - pressAt_);
    down_ = false;
    const bool wasHold = holdFired_;
    holdFired_ = false;
    if (!wasHold && duration < 1000u) {
      return Event::Tap;
    }
  }
  return Event::None;
}

}  // namespace gobuddy
