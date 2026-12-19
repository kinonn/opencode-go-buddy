#pragma once

#include <cstdint>

#include <gobuddy/touch_logic.h>

void touchBegin();
gobuddy::TouchLogic::Event touchPoll(uint32_t nowMs);
