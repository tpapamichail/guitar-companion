#pragma once

#include "gc/support/Warnings.h"

#include "gc/analysis/SongAnalysis.h"
#include "gc/domain/MixerState.h"
#include "gc/domain/PracticeData.h"
#include "gc/domain/StemKind.h"
#include "gc/domain/Take.h"
#include "gc/support/Date.h"
#include "gc/support/Uuid.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

GC_BEGIN_EXACT_FLOAT_COMPARE
namespace gc
{
struct SeparationRecord
{
    std::string modelID;
    std::string modelName;
    QualityTier quality = QualityTier::balanced;
    Date date;
    double elapsedSeconds = 0;

    friend bool operator== (const SeparationRecord&, const SeparationRecord&) = default;
};

/** A song in the local library. File references are relative to the song's own
    directory (see `AppPaths::songDirectory`), so the library can be moved.
    Persisted as the JSON document described in docs/JUCE_PORT_PLAN.md §4.2
    (see gc::persist::encodeSong / decodeSong). */
struct Song
{
    Uuid id;
    std::string title;
    std::string artist;
    std::string album;
    double durationSeconds = 0;
    double sampleRate = 0;
    /** Managed copy of the imported audio inside the song directory. */
    std::string sourceFileName;
    /** Where the user imported the file from. Reference only; never modified. */
    std::string originalPath;
    std::optional<std::string> artworkFileName;
    std::map<StemKind, std::string> stems;
    std::optional<SeparationRecord> separation;
    std::optional<MixerState> mixer;
    bool isFavorite = false;
    Date dateImported;
    std::optional<Date> lastPracticed;
    std::vector<SavedLoop> loops;
    PracticeSettings practice;
    std::vector<SavedMix> mixes;
    std::optional<SongAnalysis> analysis;
    /** Original editable LRC or plain text, independent of the current separation. */
    std::optional<std::string> lyrics;
    /** Guitar recordings aligned to the song, newest last. */
    std::vector<Take> takes;

    /** Stems in display order. */
    std::vector<StemKind> stemSummary() const;
    bool hasStems() const { return ! stems.empty(); }
    /** Folder (relative to the song directory) holding the current stems. */
    std::optional<std::string> stemsFolder() const;

    std::string nextLoopName (const std::string& prefix) const;
    std::string nextMixName (const std::string& prefix) const;
    std::string nextTakeName (const std::string& prefix) const;

    friend bool operator== (const Song&, const Song&) = default;
};
} // namespace gc
GC_END_EXACT_FLOAT_COMPARE
