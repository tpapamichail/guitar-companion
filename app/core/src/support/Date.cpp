#include "gc/support/Date.h"

#include <chrono>

namespace gc
{
Date Date::fromUnix (double unixSeconds) { return { unixSeconds - unixToReferenceDate }; }

Date Date::now()
{
    const auto since1970 = std::chrono::duration<double> (std::chrono::system_clock::now().time_since_epoch());
    return fromUnix (since1970.count());
}

double Date::unixSeconds() const { return sinceReferenceDate + unixToReferenceDate; }
Date Date::adding (double seconds) const { return { sinceReferenceDate + seconds }; }
double Date::secondsSince (Date other) const { return sinceReferenceDate - other.sinceReferenceDate; }
} // namespace gc
