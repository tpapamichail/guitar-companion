#pragma once

#include "gc/analysis/SongAnalysis.h"
#include "gc/domain/LoopRegion.h"

#include <optional>

namespace gc
{
/** A snapshot of the chord change the player will hear next. */
struct ChordGuide
{
    struct Entry
    {
        Chord chord;
        bool isUncertain = false;

        friend bool operator== (const Entry&, const Entry&) = default;
    };

    std::optional<Entry> current;
    std::optional<Entry> next;
    /** Wall-clock seconds, including any remaining count-in. */
    std::optional<double> secondsRemaining;
    /** Travels at a constant musical speed over the final four beats. */
    double progress = 0;
    bool isOnset = false;
    bool isCountingIn = false;
};

/** Swift `chordGuide(at:loop:rate:transpose:leadIn:justStarted:)` arguments after `at`. */
struct ChordGuideOptions
{
    std::optional<LoopRegion> loop;
    float rate = 1;
    int transpose = 0;
    /** Remaining count-in, in source seconds. */
    double leadIn = 0;
    bool justStarted = false;
};

/** Time and lead-in are measured in source seconds, including at reduced speed. */
ChordGuide chordGuide (const SongAnalysis& analysis, double time, const ChordGuideOptions& options = {});
} // namespace gc
