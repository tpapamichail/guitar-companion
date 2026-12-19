#pragma once

#include "gc/analysis/SongAnalysis.h"

#include <cstdint>
#include <optional>
#include <set>
#include <vector>

namespace gc
{
/** Clicks before playback starts, in notated units of the song's meter. */
struct CountIn
{
    int beats = 0;
    double bpm = 0;
    int beatsPerBar = 4;
    /** Count-in beat indices that start a secondary group (accented). */
    std::set<int> groups;

    CountIn (int beats, double bpm, int beatsPerBar = 4);
    /** `bars` of the analysis' meter at its click rate; follows its beat map if any. */
    CountIn (int bars, const SongAnalysis& analysis);

    /** This count-in with the tempo of the song at `time` (the beat map is dropped). */
    CountIn starting (double time) const;
    std::int64_t frames (double sampleRate) const;

    friend bool operator== (const CountIn&, const CountIn&) = default;

private:
    /** Copy of the analysis' beat map (times + shift), Swift `beatMap`. */
    std::optional<std::vector<double>> mapTimes;
    double mapShift = 0;
};
} // namespace gc
