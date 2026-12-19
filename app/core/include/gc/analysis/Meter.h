#pragma once

#include "gc/support/Warnings.h"

#include <array>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

GC_BEGIN_EXACT_FLOAT_COMPARE
namespace gc
{
/** Each position is a quarter note in simple meters or an eighth note in
    compound and asymmetric meters. Group starts have a secondary accent. */
enum class Meter
{
    twoFour,
    threeFour,
    fourFour,
    five32,
    five23,
    sixEight,
    seven322,
    seven223,
    seven232,
    nine2223,
    nine2232,
    nine2322,
    nine3222,
    nine333,
    twelveEight
};

/** Swift `Meter.allCases`, in declaration order. */
extern const std::array<Meter, 15> allMeters;

/** Raw value as persisted, e.g. "sixEight". */
std::string_view toString (Meter meter);
std::optional<Meter> parseMeter (std::string_view text);

/** "6/8 · 3+3"; just "4/4" for single-group meters. */
std::string meterLabel (Meter meter);
int meterDenominator (Meter meter);
std::vector<int> meterGroups (Meter meter);
int meterUnits (Meter meter);
/** Zero-based unit indices where a group other than the first starts. */
std::set<int> meterGroupStarts (Meter meter);

/** Offset and group positions are zero-based, in notated units. */
struct MeterEstimate
{
    Meter meter = Meter::fourFour;
    int offset = 0;
    int division = 1;
    double confidence = 0;

    friend bool operator== (const MeterEstimate&, const MeterEstimate&) = default;
};
} // namespace gc
GC_END_EXACT_FLOAT_COMPARE
