#include "gc/analysis/CountIn.h"

#include <algorithm>
#include <cmath>

namespace gc
{
CountIn::CountIn (int beatCount, double tempo, int barLength)
    : beats (beatCount), bpm (tempo), beatsPerBar (std::max (1, barLength))
{
}

CountIn::CountIn (int bars, const SongAnalysis& analysis)
    : CountIn (bars * analysis.beatsPerBar(), analysis.bpm() * static_cast<double> (analysis.clickDivision()),
               analysis.beatsPerBar())
{
    const auto starts = meterGroupStarts (analysis.meter());
    for (int i = 0; i < beats; ++i)
        if (starts.count (i % beatsPerBar) != 0)
            groups.insert (i);
    if (const auto map = analysis.beatMap())
    {
        mapTimes = std::vector<double> (map->times().begin(), map->times().end());
        mapShift = map->shift();
    }
}

CountIn CountIn::starting (double time) const
{
    auto count = *this;
    if (mapTimes)
        if (const auto map = BeatMap::make (*mapTimes, mapShift))
            count.bpm = map->bpm (time);
    count.mapTimes = std::nullopt;
    count.mapShift = 0;
    return count;
}

std::int64_t CountIn::frames (double sampleRate) const
{
    return static_cast<std::int64_t> (std::round (static_cast<double> (beats) * 60 / bpm * sampleRate));
}
} // namespace gc
