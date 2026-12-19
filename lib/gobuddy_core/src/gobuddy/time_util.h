#pragma once

#include <cstddef>
#include <cstdint>

namespace gobuddy {

// Parses an ISO-8601 UTC instant: YYYY-MM-DDTHH:MM:SS[.fraction]Z.
bool parseIso8601Utc(const char* text, int64_t& outEpoch);

// Converts Unix seconds (UTC) to a proleptic Gregorian calendar date.
void epochToUtcDate(int64_t epoch, int& year, unsigned& month, unsigned& day);

// Writes "YYYY-MM-01" for the UTC month containing epoch (buffer size >= 11).
void formatMonthStart(int64_t epoch, char out[11]);

// Writes "YYYY-MM-DD" for the UTC date of epoch (buffer size >= 11).
void formatUtcDate(int64_t epoch, char out[11]);

// Writes e.g. "JAN 9" for the UTC date of epoch.
void formatMonthDay(int64_t epoch, char* out, size_t outSize);

// Whole UTC days since 1970-01-01.
int64_t utcDayNumber(int64_t epoch);

}  // namespace gobuddy
