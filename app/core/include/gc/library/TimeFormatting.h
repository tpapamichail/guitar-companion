#pragma once

#include <string>

namespace gc::TimeFormatting
{
/** "m:ss", or "h:mm:ss" from one hour; "0:00" for non-finite or non-positive values.
    Seconds are truncated, as in the Swift app. */
std::string clock (double seconds);
} // namespace gc::TimeFormatting
