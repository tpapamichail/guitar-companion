#pragma once

#include "gc/support/Warnings.h"

#include "gc/analysis/BeatMap.h"
#include "gc/analysis/Meter.h"
#include "gc/analysis/MusicTheory.h"
#include "gc/domain/LoopRegion.h"

#include <optional>
#include <set>
#include <string>
#include <vector>

GC_BEGIN_EXACT_FLOAT_COMPARE
namespace gc
{
/** Tempo, beat grid, key and chords of a song: detected values plus the user's
    corrections, which always win.

    Fields from WP1 (persisted keys: see SongCodec); derived values and editing
    rules from WP6b (SongAnalysisLogic.cpp). Free functions for the metronome
    light, chord guide and count-in live in MetronomeBeat.h, ChordGuide.h and
    CountIn.h.
*/
struct SongAnalysis
{
    /** Bump when the algorithms change so stored results are recomputed. */
    static constexpr int currentVersion = 5;

    int version = currentVersion;
    /** Stems folder the analysis was computed from (re-separating invalidates it). */
    std::string stemsFolder;
    double detectedBPM = 0;
    double bpmConfidence = 0;
    double detectedFirstBeat = 0;
    /** Absolute source times. Absent for older analyses and weak rhythmic evidence. */
    std::optional<std::vector<double>> detectedBeats;
    std::optional<MusicalKey> detectedKey;
    double keyConfidence = 0;
    std::vector<ChordSegment> chords;
    std::optional<MeterEstimate> detectedMeter;
    std::optional<Meter> meterOverride;
    std::optional<double> bpmOverride;
    std::optional<double> firstBeatOverride;
    std::optional<MusicalKey> keyOverride;
    /** Absolute grid index marked by the user. Required in documents.
        Reapply the modulus after a meter edit. */
    int barOffset = 0;

    // Derived values (WP6b)

    Meter meter() const;
    double meterConfidence() const;
    int beatsPerBar() const;
    /** Selects the meter with that many units (none if there is no such meter). */
    void setBeatsPerBar (int units);
    /** Numbered clicks per displayed tempo pulse (1…3). */
    int clickDivision() const;
    int clickOffset() const;

    double bpm() const;
    double firstBeat() const;
    /** The detected beats, unless a fixed tempo was chosen. Views `detectedBeats`. */
    std::optional<BeatMap> beatMap() const;
    bool followsTempoChanges() const;
    std::optional<MusicalKey> key() const;
    double beatPeriod() const;
    /** Seconds between numbered clicks. */
    double clickPeriod() const;
    bool hasCorrections() const;

    // Editing

    /** Keep manual choices, never the previous detector's meter or phase. */
    void restoreCorrections (const SongAnalysis& previous);
    /** An explicit BPM selects a steady pulse even if it matches the song average. */
    void setFixedTempo (double value);
    void resetCorrections();
    /** Moves the grid so a beat falls on `time` and makes it beat one of a bar; the tempo is kept. */
    void setBeatOne (double time);

    // Grid

    std::vector<double> beatTimes (double duration) const;
    bool isDownbeat (int index) const;

    /** Beats and the indices of bar starts, for rendering the metronome. */
    struct ClickGrid
    {
        std::vector<double> beats;
        std::set<int> downbeats;
        std::set<int> groups;
    };
    ClickGrid clickGrid (double duration) const;

    /** Cache file name that changes whenever the click track would sound different.
        Byte-identical to the Swift app's name (FNV-1a over the same bytes). */
    std::string clickTrackFileName() const;

    // Chords and practice

    std::optional<ChordSegment> chord (double time) const;
    double practiceBPM (float rate, std::optional<double> time = std::nullopt) const;
    /** The next distinct harmony that will actually play, including wrapping at B. */
    std::optional<ChordSegment> nextChord (double after, const std::optional<LoopRegion>& loop) const;

    struct UpcomingChord
    {
        ChordSegment segment;
        /** Source seconds until it is heard. */
        double delay = 0;
    };
    /** Keep a continuous chord across B → A. A rest ends the hold, even if the
        first chord after the rest has the same name. */
    std::optional<UpcomingChord> nextEntry (double after, const std::optional<LoopRegion>& loop) const;

    friend bool operator== (const SongAnalysis&, const SongAnalysis&) = default;
};

/** Swift `ChordSegment.isUncertain`. */
bool isUncertain (const ChordSegment& segment);
} // namespace gc
GC_END_EXACT_FLOAT_COMPARE
