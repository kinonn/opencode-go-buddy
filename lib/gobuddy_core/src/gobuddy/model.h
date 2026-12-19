#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace gobuddy {

constexpr size_t kLineCols = 21;
constexpr size_t kLineCapacity = kLineCols + 1;

struct GoMeter {
  int percent;
  bool limited;
  int64_t resetsAt;

  GoMeter(int p = 0, bool l = false, int64_t r = 0) : percent(p), limited(l), resetsAt(r) {}
};

struct GoUsage {
  GoMeter rolling;
  GoMeter weekly;
  GoMeter monthly;
};

struct MonthStats {
  uint64_t costMicroCents;
  uint64_t requests;
  uint64_t tokens;

  MonthStats(uint64_t c = 0, uint64_t r = 0, uint64_t t = 0)
      : costMicroCents(c), requests(r), tokens(t) {}
};

struct Budget {
  bool available;
  uint64_t limitMicroCents;
  uint64_t spentMicroCents;
  int64_t resetsAt;

  Budget(bool a = false, uint64_t limit = 0, uint64_t spent = 0, int64_t reset = 0)
      : available(a), limitMicroCents(limit), spentMicroCents(spent), resetsAt(reset) {}

  uint64_t leftMicroCents() const {
    return spentMicroCents >= limitMicroCents ? 0 : limitMicroCents - spentMicroCents;
  }
};

}  // namespace gobuddy
