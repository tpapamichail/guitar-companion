#include "gc/library/TimeFormatting.h"

#include <cmath>
#include <cstdint>
#include <cstdio>

namespace gc::TimeFormatting
{
std::string clock (double seconds)
{
    if (! std::isfinite (seconds) || seconds <= 0)
        return "0:00";
    // Swift's Int(seconds) traps beyond Int.max; clamp instead.
    const auto total = seconds >= 9.0e18 ? INT64_C (9000000000000000000) : static_cast<std::int64_t> (seconds);
    const auto h = total / 3600, m = (total % 3600) / 60, s = total % 60;
    char text[48];
    if (h > 0)
        std::snprintf (text, sizeof (text), "%lld:%02lld:%02lld", static_cast<long long> (h),
                       static_cast<long long> (m), static_cast<long long> (s));
    else
        std::snprintf (text, sizeof (text), "%lld:%02lld", static_cast<long long> (m), static_cast<long long> (s));
    return text;
}
} // namespace gc::TimeFormatting
