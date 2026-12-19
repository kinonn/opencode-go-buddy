#include <gobuddy/format.h>

#include <gobuddy/time_util.h>

#include <algorithm>
#include <cstdio>

namespace gobuddy {
namespace {

constexpr uint64_t kMicroPerCent = 1000000ULL;
constexpr uint64_t kMicroPerDollar = 100000000ULL;

enum class MoneyStyle { Full, Whole, Compact };

std::string clampLine(std::string line) {
  if (line.size() > kLineCols) {
    line.resize(kLineCols);
  }
  return line;
}

std::string padLeft(const std::string& text, size_t width) {
  if (text.size() >= width) {
    return text;
  }
  return std::string(width - text.size(), ' ') + text;
}

std::string padRight(const std::string& text, size_t width) {
  if (text.size() >= width) {
    return text;
  }
  return text + std::string(width - text.size(), ' ');
}

std::string moneyFull(uint64_t microCents) {
  if (microCents == 0) {
    return "$0.00";
  }
  if (microCents < kMicroPerCent) {
    return "<$0.01";
  }
  const uint64_t cents = (microCents + kMicroPerCent / 2) / kMicroPerCent;
  if (cents < 100000ULL) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "$%llu.%02llu",
                  static_cast<unsigned long long>(cents / 100),
                  static_cast<unsigned long long>(cents % 100));
    return std::string(buf);
  }
  const uint64_t dollars = (microCents + kMicroPerDollar / 2) / kMicroPerDollar;
  return "$" + std::to_string(static_cast<unsigned long long>(dollars));
}

std::string moneyWhole(uint64_t microCents) {
  if (microCents == 0) {
    return "$0";
  }
  if (microCents < kMicroPerCent) {
    return "<$0.01";
  }
  const uint64_t dollars = (microCents + kMicroPerDollar / 2) / kMicroPerDollar;
  return "$" + std::to_string(static_cast<unsigned long long>(dollars));
}

std::string moneyCompact(uint64_t microCents) {
  if (microCents == 0) {
    return "$0";
  }
  if (microCents < kMicroPerCent) {
    return "<$0.01";
  }
  const uint64_t dollars = (microCents + kMicroPerDollar / 2) / kMicroPerDollar;
  return "$" + formatCompact(dollars);
}

std::string money(MoneyStyle style, uint64_t microCents) {
  switch (style) {
    case MoneyStyle::Full:
      return moneyFull(microCents);
    case MoneyStyle::Whole:
      return moneyWhole(microCents);
    case MoneyStyle::Compact:
      return moneyCompact(microCents);
  }
  return moneyFull(microCents);
}

int displayPercent(const GoMeter& meter) {
  if (meter.limited) {
    return 100;
  }
  return std::max(0, std::min(100, meter.percent));
}

std::string meterLine(const char* label, const GoMeter& meter, int64_t nowEpoch) {
  const std::string pct = formatPercent(displayPercent(meter));
  const std::string cd = formatCountdown(meter.resetsAt - nowEpoch);
  const std::string labelField = padRight(label, 7);

  if (pct.size() <= 3) {
    const std::string cdText = cd == "now" ? cd : "in " + cd;
    return labelField + " " + padLeft(pct, 3) + " " + padLeft(cdText, 9);
  }
  return labelField + " " + pct + " " + padLeft(cd, 8);
}

std::string costLine(uint64_t costMicroCents, const std::string& requestsText) {
  const MoneyStyle styles[] = {MoneyStyle::Full, MoneyStyle::Whole, MoneyStyle::Compact};
  const char* gaps[] = {"  ", " "};
  for (size_t i = 0; i < 3; ++i) {
    for (size_t g = 0; g < 2; ++g) {
      std::string line = "COST " + money(styles[i], costMicroCents) + gaps[g] + "REQ " + requestsText;
      if (line.size() <= kLineCols) {
        return line;
      }
    }
  }
  return clampLine("COST " + money(MoneyStyle::Compact, costMicroCents) + " REQ " + requestsText);
}

}  // namespace

std::string formatCountdown(int64_t remainingSec) {
  if (remainingSec <= 0) {
    return "now";
  }
  if (remainingSec < 60) {
    return "<1m";
  }
  const uint64_t totalMinutes = static_cast<uint64_t>(remainingSec / 60);
  const uint64_t days = totalMinutes / 1440;
  const uint64_t hours = (totalMinutes % 1440) / 60;
  const uint64_t minutes = totalMinutes % 60;

  if (days > 0) {
    std::string out = std::to_string(static_cast<unsigned long long>(days)) + "d";
    if (hours > 0) {
      out += std::to_string(static_cast<unsigned long long>(hours)) + "h";
    }
    return out;
  }
  if (hours > 0) {
    std::string out = std::to_string(static_cast<unsigned long long>(hours)) + "h";
    if (minutes > 0) {
      out += std::to_string(static_cast<unsigned long long>(minutes)) + "m";
    }
    return out;
  }
  return std::to_string(static_cast<unsigned long long>(minutes)) + "m";
}

std::string formatPercent(int percent) {
  const int p = std::max(0, std::min(100, percent));
  return std::to_string(p) + "%";
}

std::string formatMoney(uint64_t microCents) {
  return moneyFull(microCents);
}

std::string formatCompact(uint64_t value) {
  if (value < 1000ULL) {
    return std::to_string(static_cast<unsigned long long>(value));
  }
  static const uint64_t kUnits[] = {1000ULL, 1000000ULL, 1000000000ULL, 1000000000000ULL};
  static const char* const kLabels[] = {"K", "M", "B", "T"};
  size_t unitIndex = 0;
  uint64_t unit = kUnits[0];
  uint64_t tenths = 0;
  for (;;) {
    const uint64_t whole = value / unit;
    const uint64_t rem = value % unit;
    tenths = whole * 10 + (rem * 10 + unit / 2) / unit;
    if (tenths >= 10000ULL && unitIndex + 1 < 4) {
      ++unitIndex;
      unit = kUnits[unitIndex];
      continue;
    }
    break;
  }
  const uint64_t whole = tenths / 10;
  const uint64_t frac = tenths % 10;
  std::string out = std::to_string(static_cast<unsigned long long>(whole));
  if (frac != 0) {
    out += ".";
    out.push_back(static_cast<char>('0' + frac));
  }
  out += kLabels[unitIndex];
  return out;
}

std::vector<std::string> goLines(const GoUsage& usage, int64_t nowEpoch) {
  std::vector<std::string> lines;
  lines.reserve(4);

  char dateBuf[16];
  formatMonthDay(usage.monthly.resetsAt, dateBuf, sizeof dateBuf);
  const std::string renew = std::string("RENEW ") + dateBuf;
  if (renew.size() + 2 <= kLineCols) {
    lines.push_back(clampLine(std::string("GO") + std::string(kLineCols - renew.size() - 2, ' ') + renew));
  } else {
    lines.push_back(clampLine(std::string("GO ") + renew));
  }

  lines.push_back(clampLine(meterLine("5-HOUR", usage.rolling, nowEpoch)));
  lines.push_back(clampLine(meterLine("WEEKLY", usage.weekly, nowEpoch)));
  lines.push_back(clampLine(meterLine("MONTHLY", usage.monthly, nowEpoch)));
  return lines;
}

std::vector<std::string> statsLines(const MonthStats& stats) {
  std::vector<std::string> lines;
  lines.reserve(2);
  lines.push_back(costLine(stats.costMicroCents, formatCompact(stats.requests)));
  lines.push_back(clampLine("TOKENS " + formatCompact(stats.tokens)));
  return lines;
}

std::vector<std::string> budgetLines(const Budget& budget, const MonthStats& stats) {
  const MoneyStyle styles[] = {MoneyStyle::Full, MoneyStyle::Whole, MoneyStyle::Compact};
  const uint64_t left = budget.leftMicroCents();
  char resetBuf[16];
  formatMonthDay(budget.resetsAt, resetBuf, sizeof resetBuf);
  const std::string reset = resetBuf;

  std::vector<std::string> lines;
  lines.reserve(5);

  std::string line0;
  for (size_t i = 0; i < 3; ++i) {
    line0 = "MONTHLY BUDGET " + money(styles[i], budget.limitMicroCents);
    if (line0.size() <= kLineCols) {
      break;
    }
  }
  lines.push_back(clampLine(line0));

  std::string line1;
  for (size_t i = 0; i < 3; ++i) {
    line1 = "LEFT " + money(styles[i], left) + "/" + money(styles[i], budget.limitMicroCents);
    if (line1.size() <= kLineCols) {
      break;
    }
  }
  lines.push_back(clampLine(line1));

  std::string line2;
  bool found = false;
  for (size_t i = 0; i < 3 && !found; ++i) {
    line2 = "SPENT " + money(styles[i], budget.spentMicroCents) + " RST " + reset;
    if (line2.size() <= kLineCols) {
      found = true;
    }
  }
  for (size_t i = 0; i < 3 && !found; ++i) {
    line2 = "SPENT " + money(styles[i], budget.spentMicroCents) + " " + reset;
    if (line2.size() <= kLineCols) {
      found = true;
    }
  }
  lines.push_back(clampLine(line2));

  const std::vector<std::string> statRows = statsLines(stats);
  lines.push_back(statRows[0]);
  lines.push_back(statRows[1]);
  return lines;
}

}  // namespace gobuddy
