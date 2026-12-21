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

struct UsageStats {
  uint64_t costMicroCents;
  uint64_t requests;
  uint64_t tokens;

  UsageStats(uint64_t c = 0, uint64_t r = 0, uint64_t t = 0)
      : costMicroCents(c), requests(r), tokens(t) {}
};

struct BillingPeriod {
  int64_t startsAt;
  int64_t resetsAt;

  BillingPeriod(int64_t s = 0, int64_t r = 0) : startsAt(s), resetsAt(r) {}
};

struct ApiKeyUsage {
  std::string name;
  uint64_t costMicroCents;
  uint64_t tokens;

  ApiKeyUsage() : name(), costMicroCents(0), tokens(0) {}
  ApiKeyUsage(const std::string& n, uint64_t c, uint64_t t = 0)
      : name(n), costMicroCents(c), tokens(t) {}
};

}  // namespace gobuddy
