#pragma once

#include "gc/support/Warnings.h"

#include <compare>

GC_BEGIN_EXACT_FLOAT_COMPARE
namespace gc
{
/** A point in time, stored like Foundation's Date: seconds since
    2001-01-01T00:00:00Z (the "reference date"). Song documents store exactly
    this value; SQLite song columns store Unix seconds (see `unixSeconds`).
*/
struct Date
{
    /** Seconds between 1970-01-01 and 2001-01-01. */
    static constexpr double unixToReferenceDate = 978307200.0;

    double sinceReferenceDate = 0.0;

    static Date fromUnix (double unixSeconds);
    static Date now();

    double unixSeconds() const;
    Date adding (double seconds) const;
    /** `self - other` in seconds (Swift `timeIntervalSince`). */
    double secondsSince (Date other) const;

    friend auto operator<=> (const Date&, const Date&) = default;
};
} // namespace gc
GC_END_EXACT_FLOAT_COMPARE
