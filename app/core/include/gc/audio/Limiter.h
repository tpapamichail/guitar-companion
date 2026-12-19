#pragma once

#include <vector>

namespace gc::audio
{
/** Clip protection at the end of the playback chain (replaces AVAudioUnitPeakLimiter).

    A look-ahead peak limiter with linked channels: below `ceiling` the gain is
    exactly 1 (the output is the input delayed by latencyFrames(), bit for bit),
    so it never "pumps" on loud but legal material. Above it, the gain ramps down
    over the look-ahead window so that no output sample exceeds the ceiling, and
    recovers with an exponential release.

    prepare() allocates; process() does not. */
class Limiter
{
public:
    static constexpr float ceiling = 0.98f;
    static constexpr double lookaheadSeconds = 0.002;
    static constexpr double releaseSeconds = 0.05;

    void prepare (double sampleRate, int numChannels);
    /** Clears the delay line and the gain state. */
    void reset() noexcept;

    int latencyFrames() const noexcept { return lookahead; }
    int numChannels() const noexcept { return channels; }

    /** In place; `numChannels` must not exceed the prepared count. */
    void process (float* const* data, int numChannels, int numFrames) noexcept;

private:
    float nextGain (float peak) noexcept;

    int channels = 0;
    int lookahead = 0;
    float releaseCoefficient = 0.0f;

    std::vector<float> delay; // channels × lookahead, interleaved by frame
    std::vector<float> required; // ring of the last lookahead + 1 required gains
    std::vector<float> envelope; // ring of the last lookahead smoothed gains
    int delayIndex = 0, requiredIndex = 0, envelopeIndex = 0;
    int framesSinceReduction = 0; // frames since a required gain was below 1
    int unityRun = 0; // consecutive envelope values of exactly 1
    float release = 1.0f;
};
} // namespace gc::audio
