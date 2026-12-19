#pragma once

#include "gc/analysis/SongAnalysis.h"

#include <optional>

namespace gc
{
/** One beat of the audible grid. The number holds until the next click, while
    the short onset pulse decays in real time at every practice speed. */
struct MetronomeBeat
{
    int number = 1;
    double pulse = 0;
    bool isCountingIn = false;

    bool isDownbeat() const { return number == 1; }

    /** The beat `elapsed` source seconds into a steady grid. */
    static std::optional<MetronomeBeat> at (double elapsed, double bpm, int beatsPerBar, int barOffset, float rate,
                                            bool countingIn);
    /** Beat `index` of the grid, `seconds` of wall-clock time after its click. */
    static MetronomeBeat make (int index, double seconds, int beatsPerBar, int barOffset, bool countingIn);

    friend bool operator== (const MetronomeBeat&, const MetronomeBeat&) = default;
};

/** The click lit at source time `time` (Swift `SongAnalysis.metronomeBeat(at:rate:)`). */
std::optional<MetronomeBeat> metronomeBeat (const SongAnalysis& analysis, double time, float rate = 1);
} // namespace gc
