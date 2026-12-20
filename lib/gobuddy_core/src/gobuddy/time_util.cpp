#include <gobuddy/time_util.h>

#include <cstdio>
#include <cstring>

namespace gobuddy {
namespace {

bool isLeapYear(int year) {
  return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

unsigned daysInMonth(int year, unsigned month) {
  static const unsigned kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month == 2 && isLeapYear(year)) {
    return 29;
  }
  return kDays[month - 1];
}

int64_t floorDiv(int64_t a, int64_t b) {
  int64_t q = a / b;
  int64_t r = a % b;
  if (r != 0 && ((r < 0) != (b < 0))) {
    --q;
  }
  return q;
}

// Howard Hinnant's days_from_civil / civil_from_days (public domain).
int64_t daysFromCivil(int y, unsigned m, unsigned d) {
  y -= m <= 2 ? 1 : 0;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return static_cast<int64_t>(era) * 146097 + static_cast<int64_t>(doe) - 719468;
}

void civilFromDays(int64_t z, int& y, unsigned& m, unsigned& d) {
  z += 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const unsigned doe = static_cast<unsigned>(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  y = static_cast<int>(yoe) + static_cast<int>(era) * 400;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  d = doy - (153 * mp + 2) / 5 + 1;
  m = mp + (mp < 10 ? 3 : -9);
  if (m <= 2) {
    ++y;
  }
}

bool readDigits(const char* p, size_t count, int& out) {
  int value = 0;
  for (size_t i = 0; i < count; ++i) {
    const char c = p[i];
    if (c < '0' || c > '9') {
      return false;
    }
    value = value * 10 + (c - '0');
  }
  out = value;
  return true;
}

}  // namespace

bool parseIso8601Utc(const char* text, int64_t& outEpoch) {
  if (text == nullptr) {
    return false;
  }
  int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
  if (!readDigits(text, 4, year) || text[4] != '-' ||
      !readDigits(text + 5, 2, month) || text[7] != '-' ||
      !readDigits(text + 8, 2, day) || text[10] != 'T' ||
      !readDigits(text + 11, 2, hour) || text[13] != ':' ||
      !readDigits(text + 14, 2, minute) || text[16] != ':' ||
      !readDigits(text + 17, 2, second)) {
    return false;
  }
  if (year < 1970 || year > 9999 || month < 1 || month > 12 ||
      day < 1 || static_cast<unsigned>(day) > daysInMonth(year, static_cast<unsigned>(month)) ||
      hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 59) {
    return false;
  }

  const char* p = text + 19;
  if (*p == '.') {
    ++p;
    size_t digits = 0;
    while (*p >= '0' && *p <= '9') {
      ++p;
      ++digits;
    }
    if (digits == 0) {
      return false;
    }
  }
  if (*p != 'Z' || *(p + 1) != '\0') {
    return false;
  }

  const int64_t days = daysFromCivil(year, static_cast<unsigned>(month), static_cast<unsigned>(day));
  outEpoch = days * 86400 + hour * 3600 + minute * 60 + second;
  return true;
}

void epochToUtcDate(int64_t epoch, int& year, unsigned& month, unsigned& day) {
  const int64_t days = floorDiv(epoch, 86400);
  if (days < 0) {
    // Algorithm supports negative days too; nothing special needed.
  }
  civilFromDays(days, year, month, day);
}

void formatUtcDate(int64_t epoch, char out[11]) {
  int year = 0;
  unsigned month = 0, day = 0;
  epochToUtcDate(epoch, year, month, day);
  std::snprintf(out, 11, "%04d-%02u-%02u", year, month, day);
}

int64_t oneMonthBeforeUtc(int64_t epoch) {
  int year = 0;
  unsigned month = 0, day = 0;
  epochToUtcDate(epoch, year, month, day);
  if (month == 1) {
    month = 12;
    --year;
  } else {
    --month;
  }
  const unsigned maxDay = daysInMonth(year, month);
  if (day > maxDay) {
    day = maxDay;
  }
  const int64_t dayNumber = daysFromCivil(year, month, day);
  const int64_t secOfDay = epoch - floorDiv(epoch, 86400) * 86400;
  return dayNumber * 86400 + secOfDay;
}

void periodSummaryDates(int64_t startsAt, int64_t resetsAt, int64_t nowEpoch,
                        char from[11], char to[11]) {
  formatUtcDate(startsAt, from);
  char resetDay[11];
  char today[11];
  formatUtcDate(resetsAt - 86400, resetDay);
  formatUtcDate(nowEpoch, today);
  if (std::strcmp(today, resetDay) < 0) {
    std::memcpy(to, today, 11);
  } else {
    std::memcpy(to, resetDay, 11);
  }
}

void formatMonthDay(int64_t epoch, char* out, size_t outSize) {
  if (out == nullptr || outSize == 0) {
    return;
  }
  static const char* const kMonths[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                        "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
  int year = 0;
  unsigned month = 0, day = 0;
  epochToUtcDate(epoch, year, month, day);
  std::snprintf(out, outSize, "%s %u", kMonths[month - 1], day);
}

int64_t utcDayNumber(int64_t epoch) {
  return floorDiv(epoch, 86400);
}

}  // namespace gobuddy
