#include "touch.h"

#include <Arduino.h>

namespace {
constexpr int kTouchPin = 7;
constexpr uint32_t kDebounceMs = 30;

gobuddy::TouchLogic logic;
bool rawLast = false;
bool stable = false;
uint32_t rawChangedAt = 0;
}  // namespace

void touchBegin() {
  pinMode(kTouchPin, INPUT_PULLDOWN);
  rawLast = digitalRead(kTouchPin) == HIGH;
  stable = rawLast;
  rawChangedAt = millis();
  logic = gobuddy::TouchLogic();
}

gobuddy::TouchLogic::Event touchPoll(uint32_t nowMs) {
  const bool raw = digitalRead(kTouchPin) == HIGH;
  if (raw != rawLast) {
    rawLast = raw;
    rawChangedAt = nowMs;
  }
  if (raw != stable && static_cast<uint32_t>(nowMs - rawChangedAt) >= kDebounceMs) {
    stable = raw;
  }
  return logic.update(stable, nowMs);
}
