#include "gc/analysis/MetronomeBeat.h"

#include <algorithm>
#include <cmath>

namespace gc
{
std::optional<MetronomeBeat> MetronomeBeat::at (double elapsed, double bpm, int beatsPerBar, int barOffset, float rate,
                                                bool countingIn)
{
    if (! (elapsed >= 0 && bpm > 0 && beatsPerBar > 0 && rate > 0))
        return std::nullopt;
    const double beats = elapsed * bpm / 60;
    const double whole = std::floor (beats);
    const double seconds = (beats - whole) * 60 / bpm / static_cast<double> (rate);
    return make (static_cast<int> (whole), seconds, beatsPerBar, barOffset, countingIn);
}

MetronomeBeat MetronomeBeat::make (int index, double seconds, int beatsPerBar, int barOffset, bool countingIn)
{
    const int position = ((index - barOffset) % beatsPerBar + beatsPerBar) % beatsPerBar;
    return { position + 1, std::max (0.0, 1 - seconds / 0.15), countingIn };
}

std::optional<MetronomeBeat> metronomeBeat (const SongAnalysis& analysis, double time, float rate)
{
    if (const auto map = analysis.beatMap())
    {
        const int i = map->index (time);
        if (i < map->start() || analysis.beatsPerBar() <= 0 || ! (rate > 0))
            return std::nullopt;
        return MetronomeBeat::make (i - map->start(), std::max (0.0, time - map->time (i)) / static_cast<double> (rate),
                                    analysis.beatsPerBar(), analysis.clickOffset(), false);
    }
    return MetronomeBeat::at (time - analysis.firstBeat(), analysis.bpm() * static_cast<double> (analysis.clickDivision()),
                              analysis.beatsPerBar(), analysis.clickOffset(), rate, false);
}
} // namespace gc
