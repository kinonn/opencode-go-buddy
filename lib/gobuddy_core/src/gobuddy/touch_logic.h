#pragma once

#include <cstdint>

namespace gobuddy {

// Classifies a debounced touch button signal into tap and hold events.
// feed with the current pressed state every loop:
//   - released after < 1000 ms  -> Tap (emitted on release)
//   - released after 1000..<10000 ms -> None
//   - held for >= 10000 ms       -> OpenSetup (emitted once while held)
class TouchLogic {
 public:
  enum class Event { None, Tap, OpenSetup };

  TouchLogic();

  Event update(bool pressed, uint32_t nowMs);

 private:
  bool down_;
  bool holdFired_;
  uint32_t pressAt_;
};

}  // namespace gobuddy
