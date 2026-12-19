#pragma once

#include "gc/analysis/SongAnalysis.h"
#include "gc/domain/StemKind.h"

#include <juce_core/juce_core.h>

#include <map>
#include <string>
#include <vector>

namespace gc
{
/** Chooses which stems feed each analysis and runs tempo, meter, key and
    chord detection on them (port of AudioAnalyzer.swift). */
struct AudioAnalyzer
{
    /** Drums carry the clearest beat; otherwise everything but the vocals. */
    static std::vector<StemKind> rhythmStems (const std::vector<StemKind>& stems);
    /** Harmony without drums (noise) and vocals (melody, vibrato). */
    static std::vector<StemKind> harmonyStems (const std::vector<StemKind>& stems);

    /** Runs tempo, key, chord and meter detection on the song's stems.
        @throws std::runtime_error when a stem cannot be read. */
    static SongAnalysis analyze (const std::map<StemKind, juce::File>& stems, const std::string& stemsFolder);

    struct Mono
    {
        std::vector<float> samples;
        double sampleRate = 44100;
    };
    /** Sum of the files, each folded to mono, at the length of the first file
        (the sample rate is the last file's). @throws std::runtime_error. */
    static Mono mono (const std::vector<juce::File>& files);
};
} // namespace gc
