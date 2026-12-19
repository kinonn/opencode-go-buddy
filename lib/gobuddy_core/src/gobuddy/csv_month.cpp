#include <gobuddy/csv_month.h>

#include <limits>
#include <vector>

namespace gobuddy {
namespace {

std::string trim(const std::string& text) {
  size_t begin = 0;
  while (begin < text.size() &&
         (text[begin] == ' ' || text[begin] == '\t' || text[begin] == '\r' || text[begin] == '\n')) {
    ++begin;
  }
  size_t end = text.size();
  while (end > begin &&
         (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r' || text[end - 1] == '\n')) {
    --end;
  }
  return text.substr(begin, end - begin);
}

bool splitCsv(const std::string& line, std::vector<std::string>& fields) {
  fields.clear();
  std::string field;
  size_t i = 0;
  const size_t n = line.size();
  while (true) {
    field.clear();
    if (i < n && line[i] == '"') {
      ++i;
      bool closed = false;
      while (i < n) {
        const char c = line[i++];
        if (c == '"') {
          if (i < n && line[i] == '"') {
            field.push_back('"');
            ++i;
          } else {
            closed = true;
            break;
          }
        } else {
          field.push_back(c);
        }
      }
      if (!closed) {
        return false;
      }
      if (i < n && line[i] != ',') {
        return false;
      }
    } else {
      while (i < n && line[i] != ',') {
        if (line[i] == '"') {
          return false;
        }
        field.push_back(line[i++]);
      }
    }
    fields.push_back(field);
    if (i >= n) {
      break;
    }
    ++i;  // consume comma
    if (i == n) {
      fields.push_back(std::string());
      break;
    }
  }
  return true;
}

bool parseUint(const std::string& text, uint64_t& out) {
  if (text.empty()) {
    return false;
  }
  uint64_t value = 0;
  for (size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    if (c < '0' || c > '9') {
      return false;
    }
    const uint64_t digit = static_cast<uint64_t>(c - '0');
    if (value > (std::numeric_limits<uint64_t>::max() - digit) / 10ULL) {
      return false;
    }
    value = value * 10ULL + digit;
  }
  out = value;
  return true;
}

bool validDay(const std::string& text) {
  if (text.size() != 10 || text[4] != '-' || text[7] != '-') {
    return false;
  }
  for (size_t i = 0; i < text.size(); ++i) {
    if (i == 4 || i == 7) {
      continue;
    }
    if (text[i] < '0' || text[i] > '9') {
      return false;
    }
  }
  return true;
}

int findColumn(const std::vector<std::string>& fields, const char* name) {
  for (size_t i = 0; i < fields.size(); ++i) {
    if (trim(fields[i]) == name) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

}  // namespace

CsvMonthAggregator::CsvMonthAggregator() : headerSeen_(false), headerOk_(false) {
  for (int i = 0; i < kColCount; ++i) {
    index_[i] = -1;
  }
}

bool CsvMonthAggregator::begin(const std::string& monthStart, const std::string& userId) {
  for (int i = 0; i < kColCount; ++i) {
    index_[i] = -1;
  }
  headerSeen_ = false;
  headerOk_ = false;
  monthStart_ = monthStart;
  userId_ = userId;
  stats_ = MonthStats();
  return !monthStart_.empty() && !userId_.empty();
}

bool CsvMonthAggregator::addLine(const std::string& line) {
  std::string clean = line;
  if (!clean.empty() && clean[clean.size() - 1] == '\r') {
    clean.erase(clean.size() - 1);
  }
  if (clean.empty()) {
    return true;
  }

  std::vector<std::string> fields;
  if (!splitCsv(clean, fields)) {
    return false;
  }

  if (!headerSeen_) {
    headerSeen_ = true;
    static const char* const kNames[kColCount] = {
        "day",          "user_id",          "requests",         "input_tokens",
        "output_tokens", "cache_read_tokens", "cache_write_5m_tokens",
        "cache_write_1h_tokens", "cost_micro_cents"};
    for (int i = 0; i < kColCount; ++i) {
      index_[i] = findColumn(fields, kNames[i]);
    }
    for (int i = 0; i < kColCount; ++i) {
      if (i == kColUser) {
        continue;
      }
      if (index_[i] < 0) {
        headerOk_ = false;
        return false;
      }
    }
    headerOk_ = true;
    return true;
  }

  if (!headerOk_) {
    return false;
  }

  for (int i = 0; i < kColCount; ++i) {
    if (i == kColUser) {
      continue;
    }
    if (static_cast<size_t>(index_[i]) >= fields.size()) {
      return false;
    }
  }
  if (index_[kColUser] >= 0 && static_cast<size_t>(index_[kColUser]) >= fields.size()) {
    return false;
  }

  const std::string day = trim(fields[static_cast<size_t>(index_[kColDay])]);
  if (!validDay(day)) {
    return false;
  }
  if (day < monthStart_) {
    return true;
  }
  if (index_[kColUser] >= 0) {
    const std::string rowUser = trim(fields[static_cast<size_t>(index_[kColUser])]);
    if (rowUser != userId_) {
      return true;
    }
  }

  uint64_t requests = 0, input = 0, output = 0, cacheRead = 0, write5m = 0, write1h = 0, cost = 0;
  if (!parseUint(trim(fields[static_cast<size_t>(index_[kColRequests])]), requests) ||
      !parseUint(trim(fields[static_cast<size_t>(index_[kColInput])]), input) ||
      !parseUint(trim(fields[static_cast<size_t>(index_[kColOutput])]), output) ||
      !parseUint(trim(fields[static_cast<size_t>(index_[kColCacheRead])]), cacheRead) ||
      !parseUint(trim(fields[static_cast<size_t>(index_[kColCacheWrite5m])]), write5m) ||
      !parseUint(trim(fields[static_cast<size_t>(index_[kColCacheWrite1h])]), write1h) ||
      !parseUint(trim(fields[static_cast<size_t>(index_[kColCost])]), cost)) {
    return false;
  }

  const uint64_t maxU64 = std::numeric_limits<uint64_t>::max();
  uint64_t tokens = input;
  const uint64_t parts[4] = {output, cacheRead, write5m, write1h};
  for (int i = 0; i < 4; ++i) {
    if (tokens > maxU64 - parts[i]) {
      return false;
    }
    tokens += parts[i];
  }
  if (stats_.requests > maxU64 - requests || stats_.tokens > maxU64 - tokens ||
      stats_.costMicroCents > maxU64 - cost) {
    return false;
  }

  stats_.requests += requests;
  stats_.tokens += tokens;
  stats_.costMicroCents += cost;
  return true;
}

bool CsvMonthAggregator::headerOk() const {
  return headerOk_;
}

MonthStats CsvMonthAggregator::stats() const {
  return stats_;
}

}  // namespace gobuddy
