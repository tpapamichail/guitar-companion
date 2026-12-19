// Derived values and editing rules of Swift's `SongAnalysis` (SongAnalysis.swift),
// ported line by line. The click-track file name must stay byte-identical to the
// Swift app's (golden/click-names.json).
#include "gc/analysis/SongAnalysis.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>

namespace gc
{
namespace
{
/** Swift `Int(x)` for the grid indices used here (never out of range in practice). */
int toIndex (double value)
{
    if (! std::isfinite (value))
        return 0;
    return static_cast<int> (std::clamp (value, static_cast<double> (std::numeric_limits<int>::min()),
                                          static_cast<double> (std::numeric_limits<int>::max())));
}

/** `String(format: "%.4f", value)`: always '.' as the decimal separator. */
std::string fixed4 (double value)
{
    char buffer[400];
    std::snprintf (buffer, sizeof (buffer), "%.4f", value);
    std::string text (buffer);
    std::replace (text.begin(), text.end(), ',', '.');
    return text;
}

constexpr std::uint64_t fnvPrime = 1099511628211ULL;
} // namespace

Meter SongAnalysis::meter() const
{
    if (meterOverride)
        return *meterOverride;
    return detectedMeter ? detectedMeter->meter : Meter::fourFour;
}

double SongAnalysis::meterConfidence() const { return detectedMeter ? detectedMeter->confidence : 0; }

int SongAnalysis::beatsPerBar() const { return meterUnits (meter()); }

void SongAnalysis::setBeatsPerBar (int units)
{
    const auto match = std::find_if (allMeters.begin(), allMeters.end(), [units] (Meter m) { return meterUnits (m) == units; });
    meterOverride = match == allMeters.end() ? std::nullopt : std::optional<Meter> (*match);
}

int SongAnalysis::clickDivision() const { return std::min (3, std::max (1, detectedMeter ? detectedMeter->division : 1)); }

int SongAnalysis::clickOffset() const
{
    const int index = firstBeatOverride ? barOffset : (detectedMeter ? detectedMeter->offset : 0);
    return std::max (0, index) % beatsPerBar();
}

double SongAnalysis::bpm() const { return bpmOverride.value_or (detectedBPM); }

double SongAnalysis::firstBeat() const
{
    if (const auto map = beatMap())
        return map->time (map->start());
    const double first = firstBeatOverride.value_or (detectedFirstBeat);
    if (! (first < 0 && bpm() > 0))
        return first;
    return first - std::floor (first / clickPeriod()) * clickPeriod();
}

std::optional<BeatMap> SongAnalysis::beatMap() const
{
    if (bpmOverride || ! detectedBeats)
        return std::nullopt;
    return BeatMap::make (*detectedBeats, firstBeatOverride.value_or (detectedFirstBeat) - detectedFirstBeat);
}

bool SongAnalysis::followsTempoChanges() const { return beatMap().has_value(); }

std::optional<MusicalKey> SongAnalysis::key() const { return keyOverride ? keyOverride : detectedKey; }

double SongAnalysis::beatPeriod() const { return 60 / bpm(); }

double SongAnalysis::clickPeriod() const { return beatPeriod() / static_cast<double> (clickDivision()); }

bool SongAnalysis::hasCorrections() const
{
    return bpmOverride.has_value() || firstBeatOverride.has_value() || keyOverride.has_value() || meterOverride.has_value();
}

void SongAnalysis::restoreCorrections (const SongAnalysis& previous)
{
    bpmOverride = previous.bpmOverride;
    keyOverride = previous.keyOverride;
    meterOverride = previous.meterOverride;
    if (! previous.firstBeatOverride)
        return;
    // An older analysis may have counted a dotted quarter as one click.
    // Anchor the new grid to the same song time, not the old click index.
    const auto map = previous.beatMap();
    if (map && previous.barOffset >= 0 && previous.barOffset < map->count() - map->start())
        setBeatOne (map->time (map->start() + previous.barOffset));
    else
        setBeatOne (previous.firstBeat() + static_cast<double> (previous.barOffset) * previous.clickPeriod());
}

void SongAnalysis::setFixedTempo (double value)
{
    const double clamped = std::min (std::max (value, 30.0), 300.0);
    if (! detectedBeats && std::abs (clamped - detectedBPM) < 0.01)
        bpmOverride = std::nullopt;
    else
        bpmOverride = clamped;
}

void SongAnalysis::resetCorrections()
{
    bpmOverride = std::nullopt;
    firstBeatOverride = std::nullopt;
    keyOverride = std::nullopt;
    meterOverride = std::nullopt;
    barOffset = 0;
}

void SongAnalysis::setBeatOne (double time)
{
    if (const auto map = beatMap())
    {
        const int nearest = map->nearestIndex (time);
        firstBeatOverride = detectedFirstBeat + (time - map->times()[static_cast<size_t> (nearest)]);
        // Like Swift, the start index comes from the grid with the new shift.
        const auto shifted = beatMap();
        const int index = nearest - (shifted ? shifted->start() : 0);
        barOffset = std::max (0, index);
        return;
    }
    const double period = clickPeriod();
    double first = std::fmod (time, period);
    if (first < 0)
        first += period;
    firstBeatOverride = first;
    const int index = toIndex (std::round ((time - first) / period));
    barOffset = std::max (0, index);
}

std::vector<double> SongAnalysis::beatTimes (double duration) const
{
    std::vector<double> times;
    if (const auto map = beatMap())
    {
        for (int i = map->start(); i < map->count(); ++i)
        {
            const double t = map->time (i);
            if (! (t < duration))
                break;
            times.push_back (t);
        }
        return times;
    }
    if (! (bpm() > 0))
        return times;
    // Swift's floating-point stride: start + i × step, no accumulated error.
    const double first = firstBeat(), period = clickPeriod();
    for (std::int64_t i = 0;; ++i)
    {
        const double t = first + static_cast<double> (i) * period;
        if (! (t < duration))
            break;
        times.push_back (t);
    }
    return times;
}

bool SongAnalysis::isDownbeat (int index) const { return (index - clickOffset()) % beatsPerBar() == 0; }

SongAnalysis::ClickGrid SongAnalysis::clickGrid (double duration) const
{
    ClickGrid grid;
    grid.beats = beatTimes (duration);
    const int n = beatsPerBar(), offset = clickOffset(), count = static_cast<int> (grid.beats.size());
    const auto secondary = meterGroupStarts (meter());
    for (int i = offset; i < count; i += n)
        grid.downbeats.insert (i);
    for (int i = 0; i < count; ++i)
        if (secondary.count ((i + n - offset) % n) != 0)
            grid.groups.insert (i);
    return grid;
}

std::string SongAnalysis::clickTrackFileName() const
{
    const auto signature = fixed4 (bpm()) + "-" + fixed4 (firstBeat()) + "-" + std::to_string (clickDivision()) + "-"
                         + std::to_string (clickOffset()) + std::string (toString (meter()));
    std::uint64_t hash = 1469598103934665603ULL; // FNV-1a, stable across launches
    for (const char byte : stemsFolder + signature)
        hash = (hash ^ static_cast<std::uint64_t> (static_cast<unsigned char> (byte))) * fnvPrime;
    if (const auto map = beatMap())
    {
        for (const double time : map->times())
            hash = (hash ^ std::bit_cast<std::uint64_t> (time)) * fnvPrime;
        hash = (hash ^ std::bit_cast<std::uint64_t> (map->shift())) * fnvPrime;
    }
    char hex[17];
    std::snprintf (hex, sizeof (hex), "%llx", static_cast<unsigned long long> (hash));
    return "click-" + std::string (hex) + ".wav";
}

std::optional<ChordSegment> SongAnalysis::chord (double time) const
{
    const auto found = std::find_if (chords.begin(), chords.end(),
                                     [time] (const ChordSegment& s) { return time >= s.start && time < s.end; });
    return found == chords.end() ? std::nullopt : std::optional<ChordSegment> (*found);
}

double SongAnalysis::practiceBPM (float rate, std::optional<double> time) const
{
    double tempo = bpm();
    if (time)
        if (const auto map = beatMap())
            tempo = map->bpm (*time) / static_cast<double> (clickDivision());
    return tempo * static_cast<double> (rate);
}

std::optional<ChordSegment> SongAnalysis::nextChord (double after, const std::optional<LoopRegion>& loop) const
{
    if (const auto entry = nextEntry (after, loop))
        return entry->segment;
    return std::nullopt;
}

std::optional<SongAnalysis::UpcomingChord> SongAnalysis::nextEntry (double time, const std::optional<LoopRegion>& loop) const
{
    const auto current = chord (time);
    std::optional<Chord> held = current ? current->chord : std::nullopt;
    double through = time;
    const auto scan = [&] (double start, double end, double offset) -> std::optional<UpcomingChord> {
        for (const auto& segment : chords)
        {
            if (! (segment.end > start))
                continue;
            if (! (segment.start < end))
                break;
            const double entry = std::max (start, segment.start);
            if (entry > through)
                held = std::nullopt;
            if (segment.chord && segment.chord != held)
                return UpcomingChord { segment, offset + (entry - start) };
            held = segment.chord;
            through = segment.end;
        }
        return std::nullopt;
    };
    if (auto next = scan (time, loop ? loop->end() : std::numeric_limits<double>::infinity(), 0))
        return next;
    if (! loop || ! (time < loop->end()))
        return std::nullopt;
    if (through < loop->end())
        held = std::nullopt;
    through = loop->start();
    return scan (loop->start(), loop->end(), loop->end() - time);
}

bool isUncertain (const ChordSegment& segment) { return segment.chord.has_value() && segment.confidence < 0.5; }
} // namespace gc
