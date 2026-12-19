#pragma once

#include <optional>
#include <vector>

namespace gc
{
/** Tempo from tapped beats: the mean interval of the last taps; a pause longer
    than two seconds starts a new measurement. */
class TapTempo
{
public:
    static constexpr double resetAfter = 2.0;
    static constexpr int window = 8;

    /** Registers a tap (seconds, any monotonic clock); returns BPM from the third tap on. */
    std::optional<double> tap (double time);

private:
    std::vector<double> taps;
};
} // namespace gc
