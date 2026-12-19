#pragma once

#include "gc/support/Warnings.h"

#include "gc/analysis/Meter.h"
#include "gc/analysis/MusicTheory.h"

#include <optional>
#include <string>
#include <vector>

GC_BEGIN_EXACT_FLOAT_COMPARE
namespace gc
{
/** Tempo, beat grid, key and chords of a song: detected values plus the user's
    corrections, which always win.

    Data only (WP1). The derived values and editing rules of Swift's
    `SongAnalysis` (bpm, firstBeat, clickTrackFileName, setBeatOne, …) are added
    by the analysis logic work package. Persisted keys: see SongCodec.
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
    /** Absolute grid index marked by the user. Required in documents. */
    int barOffset = 0;

    friend bool operator== (const SongAnalysis&, const SongAnalysis&) = default;
};
} // namespace gc
GC_END_EXACT_FLOAT_COMPARE
