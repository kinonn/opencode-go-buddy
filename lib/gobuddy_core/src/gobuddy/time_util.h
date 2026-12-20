#pragma once

#include <cstddef>
#include <cstdint>

namespace gobuddy {

// Parses an ISO-8601 UTC instant: YYYY-MM-DDTHH:MM:SS[.fraction]Z.
bool parseIso8601Utc(const char* text, int64_t& outEpoch);

// Converts Unix seconds (UTC) to a proleptic Gregorian calendar date.
void epochToUtcDate(int64_t epoch, int& year, unsigned& month, unsigned& day);

// Writes e.g. "JAN 9" for the UTC date of epoch.
void formatMonthDay(int64_t epoch, char* out, size_t outSize);

}  // namespace gobuddy
