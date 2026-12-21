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

std::string labeledLine(const std::string& label, const std::string& value) {
  const size_t used = label.size() + value.size();
  const size_t spaces = kLineCols > used ? kLineCols - used : 1;
  return clampLine(label + std::string(spaces, ' ') + value);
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

std::string moneyForWidth(uint64_t microCents, size_t width) {
  const MoneyStyle styles[] = {MoneyStyle::Full, MoneyStyle::Whole, MoneyStyle::Compact};
  for (size_t i = 0; i < 3; ++i) {
    std::string text = money(styles[i], microCents);
    if (text.size() <= width) {
      return text;
    }
  }
  return money(MoneyStyle::Compact, microCents);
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
    return labelField + " " + padLeft(pct, 3) + " " + padLeft(cd, 9);
  }
  return labelField + " " + pct + " " + padLeft(cd, 8);
}

std::string compactValue(uint64_t value, bool alwaysTenths) {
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
  if (frac != 0 || alwaysTenths) {
    out += ".";
    out.push_back(static_cast<char>('0' + frac));
  }
  out += kLabels[unitIndex];
  return out;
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
  return compactValue(value, false);
}

std::vector<std::string> goLines(const GoUsage& usage, int64_t nowEpoch) {
  std::vector<std::string> lines;
  lines.reserve(3);
  lines.push_back(clampLine(meterLine("5-hour", usage.rolling, nowEpoch)));
  lines.push_back(clampLine(meterLine("Weekly", usage.weekly, nowEpoch)));
  lines.push_back(clampLine(meterLine("Monthly", usage.monthly, nowEpoch)));
  return lines;
}

std::vector<std::string> billingLines(const BillingPeriod& period, const UsageStats& stats) {
  char startBuf[16];
  char resetBuf[16];
  formatMonthDay(period.startsAt, startBuf, sizeof startBuf);
  formatMonthDay(period.resetsAt, resetBuf, sizeof resetBuf);

  std::vector<std::string> lines;
  lines.reserve(4);
  std::string range = std::string(startBuf) + " - " + resetBuf;
  if (range.size() > kLineCols - 7) {
    range = std::string(startBuf) + "-" + resetBuf;
  }
  lines.push_back(labeledLine("Period", range));

  const MoneyStyle styles[] = {MoneyStyle::Full, MoneyStyle::Whole, MoneyStyle::Compact};
  std::string costValue;
  for (size_t i = 0; i < 3; ++i) {
    costValue = money(styles[i], stats.costMicroCents);
    if (costValue.size() <= kLineCols - 5) {
      break;
    }
  }
  lines.push_back(labeledLine("Cost", costValue));

  const std::string exact = std::to_string(static_cast<unsigned long long>(stats.requests));
  const std::string requests =
      exact.size() <= kLineCols - 9 ? exact : formatCompact(stats.requests);
  lines.push_back(labeledLine("Requests", requests));
  lines.push_back(labeledLine("Tokens", formatCompact(stats.tokens)));
  return lines;
}

uint64_t roundedSharePercent(uint64_t value, uint64_t total) {
  long double percent = 0.0L;
  if (total > 0) {
    percent = static_cast<long double>(value) * 100.0L / static_cast<long double>(total);
  }
  uint64_t share = static_cast<uint64_t>(percent + 0.5L);
  if (share > 100) {
    share = 100;
  }
  return share;
}

std::string apiKeyRow(const std::string& name, uint64_t share, const std::string& valueText) {
  std::string shown = name.empty() ? std::string("Removed key") : name;
  if (shown.size() > 10) {
    shown.resize(10);
  }
  const std::string shareText = std::to_string(static_cast<unsigned long long>(share)) + "%";
  return clampLine(padRight(shown, 10) + padLeft(shareText, 4) + " " + padLeft(valueText, 6));
}

std::string tokenValueText(uint64_t tokens) {
  std::string text = compactValue(tokens, true);
  if (text.size() > 6) {
    text.resize(6);
  }
  return text;
}

size_t apiKeyPageCount(const std::vector<ApiKeyUsage>& keys) {
  size_t positive = 0;
  for (size_t i = 0; i < keys.size(); ++i) {
    if (keys[i].costMicroCents > 0) {
      ++positive;
    }
  }
  return positive == 0 ? 1 : (positive + 4) / 5;
}

std::vector<std::string> apiKeyShareLines(const std::vector<ApiKeyUsage>& keys, size_t page) {
  std::vector<ApiKeyUsage> positive;
  positive.reserve(keys.size());
  uint64_t total = 0;
  for (size_t i = 0; i < keys.size(); ++i) {
    if (keys[i].costMicroCents == 0) {
      continue;
    }
    total += keys[i].costMicroCents;
    positive.push_back(keys[i]);
  }
  if (positive.empty()) {
    return std::vector<std::string>(1, "NO API KEY USAGE");
  }
  std::sort(positive.begin(), positive.end(),
            [](const ApiKeyUsage& a, const ApiKeyUsage& b) {
              if (a.costMicroCents != b.costMicroCents) {
                return a.costMicroCents > b.costMicroCents;
              }
              return a.name < b.name;
            });

  const size_t kPageRows = 5;
  const size_t pageCount = (positive.size() + kPageRows - 1) / kPageRows;
  if (page >= pageCount) {
    page = pageCount - 1;
  }
  const size_t begin = page * kPageRows;
  const size_t end = std::min(begin + kPageRows, positive.size());
  std::vector<std::string> lines;
  lines.reserve(end - begin);
  for (size_t i = begin; i < end; ++i) {
    const uint64_t cost = positive[i].costMicroCents;
    lines.push_back(apiKeyRow(positive[i].name, roundedSharePercent(cost, total),
                              moneyForWidth(cost, 6)));
  }
  return lines;
}

size_t apiKeyTokenPageCount(const std::vector<ApiKeyUsage>& keys) {
  size_t positive = 0;
  for (size_t i = 0; i < keys.size(); ++i) {
    if (keys[i].tokens > 0) {
      ++positive;
    }
  }
  return positive == 0 ? 1 : (positive + 4) / 5;
}

std::vector<std::string> apiKeyTokenShareLines(const std::vector<ApiKeyUsage>& keys, size_t page) {
  std::vector<ApiKeyUsage> positive;
  positive.reserve(keys.size());
  uint64_t total = 0;
  for (size_t i = 0; i < keys.size(); ++i) {
    if (keys[i].tokens == 0) {
      continue;
    }
    total += keys[i].tokens;
    positive.push_back(keys[i]);
  }
  if (positive.empty()) {
    return std::vector<std::string>(1, "NO API KEY USAGE");
  }
  std::sort(positive.begin(), positive.end(),
            [](const ApiKeyUsage& a, const ApiKeyUsage& b) {
              if (a.tokens != b.tokens) {
                return a.tokens > b.tokens;
              }
              return a.name < b.name;
            });

  const size_t kPageRows = 5;
  const size_t pageCount = (positive.size() + kPageRows - 1) / kPageRows;
  if (page >= pageCount) {
    page = pageCount - 1;
  }
  const size_t begin = page * kPageRows;
  const size_t end = std::min(begin + kPageRows, positive.size());
  std::vector<std::string> lines;
  lines.reserve(end - begin);
  for (size_t i = begin; i < end; ++i) {
    const uint64_t tokens = positive[i].tokens;
    lines.push_back(apiKeyRow(positive[i].name, roundedSharePercent(tokens, total),
                              tokenValueText(tokens)));
  }
  return lines;
}

}  // namespace gobuddy
