#pragma once

#include <cstddef>
#include <cstdint>

namespace gobuddy {

// Parses an ISO-8601 UTC instant: YYYY-MM-DDTHH:MM:SS[.fraction]Z.
bool parseIso8601Utc(const char* text, int64_t& outEpoch);

// Converts Unix seconds (UTC) to a proleptic Gregorian calendar date.
void epochToUtcDate(int64_t epoch, int& year, unsigned& month, unsigned& day);

// Returns the UTC timestamp one calendar month before epoch, clamping the day
// to the previous month's length (e.g. Mar 31 -> Feb 28/29) and keeping the
// time of day. Used to derive the Go billing-period start from its monthly
// reset timestamp.
int64_t oneMonthBeforeUtc(int64_t epoch);

// Writes "YYYY-MM-DD" for the UTC date of epoch (buffer size >= 11).
void formatUtcDate(int64_t epoch, char out[11]);

// Writes inclusive UTC dates for Console's "This period" usage summary:
// from the period start date through min(today, day before reset). Both
// buffers must be at least 11 bytes.
void periodSummaryDates(int64_t startsAt, int64_t resetsAt, int64_t nowEpoch,
                        char from[11], char to[11]);

// Writes e.g. "JAN 9" for the UTC date of epoch.
void formatMonthDay(int64_t epoch, char* out, size_t outSize);

// Whole UTC days since 1970-01-01.
int64_t utcDayNumber(int64_t epoch);

}  // namespace gobuddy
