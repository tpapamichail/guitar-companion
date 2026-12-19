#pragma once

#include "gc/analysis/Chromagram.h"
#include "gc/analysis/MusicTheory.h"

#include <optional>
#include <span>
#include <vector>

namespace gc
{
/** Match chroma against triads, suspensions and seventh chords (84 templates),
    smoothed with a Viterbi pass so short noise does not flip the chord, then
    add sustained bass notes as slash chords (port of ChordEstimator.swift). */
struct ChordEstimator
{
    /** Penalty for changing chord between neighbouring frames (in cosine units). */
    static constexpr float switchPenalty = 0.35f;
    /** Frames quieter than this fraction of the loudest frame count as no chord. */
    static constexpr float silenceRatio = 0.02f;

    /** @param beatTimes pool frames per beat when given, otherwise one unit per frame. */
    static std::vector<ChordSegment> estimate (std::span<const float> signal, double sampleRate,
                                               const std::optional<std::vector<double>>& beatTimes);
    static std::vector<ChordSegment> estimate (const Chromagram& chroma, double duration,
                                               const std::optional<std::vector<double>>& beatTimes);
};
} // namespace gc
