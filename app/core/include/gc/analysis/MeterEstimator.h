#pragma once

#include "gc/analysis/Meter.h"
#include "gc/analysis/MusicTheory.h"

#include <optional>
#include <span>
#include <vector>

namespace gc
{
/** Fit recurring accent patterns to the tracked pulse and its subdivisions
    (port of MeterEstimator.swift). Phase is searched separately for each
    pattern so the song can have a pickup. */
struct MeterEstimator
{
    /** nullopt for fewer than six beats, no drums or no pattern that fits. */
    static std::optional<MeterEstimate> estimate (const std::vector<double>& beats, std::span<const float> drums,
                                                  std::optional<std::span<const float>> bass, double sampleRate,
                                                  const std::vector<ChordSegment>& chords);

    /** Splits every beat into `division` ticks (plus pickup ticks before the
        first beat, from −15 ms), ending before `duration`. */
    static std::vector<double> subdivide (const std::vector<double>& beats, int division, double duration);
};
} // namespace gc
