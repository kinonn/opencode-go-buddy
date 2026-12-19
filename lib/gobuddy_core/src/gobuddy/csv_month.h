#pragma once

#include <string>

#include <gobuddy/model.h>

namespace gobuddy {

// Streaming aggregator for the Console usage export CSV. The first non-empty
// line passed to addLine() is the header; later lines are data rows.
class CsvMonthAggregator {
 public:
  CsvMonthAggregator();

  // Resets all state and sets the inclusive minimum day ("YYYY-MM-DD") and the
  // member id used to ignore rows for other users when a user_id column exists.
  bool begin(const std::string& monthStart, const std::string& userId);

  // Feeds one CSV line. Returns false when the header is invalid or a data row
  // is malformed (malformed rows do not change the totals).
  bool addLine(const std::string& line);

  bool headerOk() const;
  MonthStats stats() const;

 private:
  enum Column {
    kColDay,
    kColUser,
    kColRequests,
    kColInput,
    kColOutput,
    kColCacheRead,
    kColCacheWrite5m,
    kColCacheWrite1h,
    kColCost,
    kColCount
  };

  int index_[kColCount];
  bool headerSeen_;
  bool headerOk_;
  std::string monthStart_;
  std::string userId_;
  MonthStats stats_;
};

}  // namespace gobuddy
