#pragma once

#include "gc/support/Warnings.h"

#include <optional>
#include <span>
#include <vector>

GC_BEGIN_EXACT_FLOAT_COMPARE
namespace gc
{
struct TempoEstimate
{
    double bpm = 120;
    /** 0…1: how strongly the beat grid stands out from the rest of the signal. */
    double confidence = 0;
    /** Time of the first beat at or after 0 s. */
    double firstBeat = 0;
    /** Source seconds in playback order, or nullopt for the constant-tempo fallback. */
    std::optional<std::vector<double>> beats;

    friend bool operator== (const TempoEstimate&, const TempoEstimate&) = default;
};

/** Tempo and beat phase from a spectral-flux onset envelope (port of TempoEstimator.swift).

    BeatTracker follows local tempo changes. When the signal lacks a reliable
    pulse, estimate a single period by autocorrelation followed by a joint
    phase and period search over the whole song.
*/
struct TempoEstimator
{
    static constexpr double minBPM = 50.0;
    static constexpr double maxBPM = 220.0;

    static TempoEstimate estimate (std::span<const float> signal, double sampleRate);

    struct OnsetEnvelope
    {
        std::vector<float> values;
        /** Frames per second. */
        double fps = 0;
        /** Time of frame 0's centre, in seconds. */
        double offset = 0;
    };
    static OnsetEnvelope onsetEnvelope (std::span<const float> signal, double sampleRate);

    /** Mean lagged products for lags 0…maxLag (zero for lags beyond the signal). */
    static std::vector<float> autocorrelation (std::span<const float> x, int maxLag);

    struct Phase
    {
        double phase = 0;
        float score = 0;
        float mean = 0;
    };
    /** Best comb phase (in frames) for a fractional period, its mean comb value,
        and the mean over all phases. */
    static Phase bestPhase (std::span<const float> envelope, double period);
};
} // namespace gc
GC_END_EXACT_FLOAT_COMPARE
