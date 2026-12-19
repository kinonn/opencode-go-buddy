#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace gobuddy {

constexpr size_t kLineCols = 21;
constexpr size_t kLineCapacity = kLineCols + 1;

struct GoMeter {
  int percent = 0;
  bool limited = false;
  int64_t resetsAt = 0;
};

struct GoUsage {
  GoMeter rolling;
  GoMeter weekly;
  GoMeter monthly;
};

struct MonthStats {
  uint64_t costMicroCents = 0;
  uint64_t requests = 0;
  uint64_t tokens = 0;
};

struct Budget {
  bool available = false;
  uint64_t limitMicroCents = 0;
  uint64_t spentMicroCents = 0;
  int64_t resetsAt = 0;

  uint64_t leftMicroCents() const {
    return spentMicroCents >= limitMicroCents ? 0 : limitMicroCents - spentMicroCents;
  }
};

}  // namespace gobuddy
