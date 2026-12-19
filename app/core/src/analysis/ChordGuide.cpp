#include "gc/analysis/ChordGuide.h"
#include "gc/support/Warnings.h"

#include <algorithm>
#include <cmath>
#include <limits>

GC_BEGIN_EXACT_FLOAT_COMPARE
namespace gc
{
ChordGuide chordGuide (const SongAnalysis& analysis, double time, const ChordGuideOptions& options)
{
    const auto entry = [&options] (const std::optional<ChordSegment>& segment) -> std::optional<ChordGuide::Entry> {
        if (! segment || ! segment->chord)
            return std::nullopt;
        return ChordGuide::Entry { segment->chord->transposed (options.transpose), isUncertain (*segment) };
    };
    const auto& loop = options.loop;
    const auto current = analysis.chord (time);
    const double speed = static_cast<double> (options.rate > 0 ? options.rate : 1);
    const bool counting = options.leadIn > 0;

    std::optional<SongAnalysis::UpcomingChord> upcoming;
    if (counting && current && current->chord)
        upcoming = SongAnalysis::UpcomingChord { *current, 0 };
    else
        upcoming = analysis.nextEntry (time, loop);

    std::optional<double> delay;
    if (upcoming)
        delay = upcoming->delay + options.leadIn;
    const double window = analysis.bpm() > 0 ? 4 * analysis.beatPeriod() : 2;
    const double progress = delay ? std::max (0.0, 1 - *delay / window) : 0;

    bool onset = false;
    if (! counting && current && current->chord)
    {
        const double start = std::max (current->start, loop ? loop->start() : 0.0);
        // Exact: `start` is a copy of the loop start when the loop cuts the chord.
        const double previous = loop && start == loop->start() ? loop->end() : start;
        const auto before = analysis.chord (std::nextafter (previous, -std::numeric_limits<double>::infinity()));
        const std::optional<Chord> beforeChord = before ? before->chord : std::nullopt;
        onset = options.justStarted
             || (time >= start && time - start < 0.16 * speed && beforeChord != current->chord);
    }

    ChordGuide guide;
    guide.current = counting ? std::nullopt : entry (current);
    guide.next = upcoming ? entry (upcoming->segment) : std::nullopt;
    if (delay)
        guide.secondsRemaining = *delay / speed;
    guide.progress = progress;
    guide.isOnset = onset;
    guide.isCountingIn = counting;
    return guide;
}
} // namespace gc
GC_END_EXACT_FLOAT_COMPARE
