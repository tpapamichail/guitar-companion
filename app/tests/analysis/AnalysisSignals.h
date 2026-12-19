// Synthetic test material shared by the analysis estimator tests. Each
// generator copies its Swift counterpart (same formulas and float/double
// precision), so the C++ and Swift estimators see the same signals.
#pragma once

#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

namespace gc::test
{
inline constexpr double analysisRate = 44100.0;

/** AnalysisTests.swift `clickTrack`: decaying sine clicks, accented every `accentEvery` beats. */
inline std::vector<float> clickTrack (double bpm, double firstBeat, double seconds, int accentEvery = 4)
{
    const double sr = analysisRate;
    std::vector<float> x (static_cast<size_t> (seconds * sr), 0.0f);
    double t = firstBeat;
    int n = 0;
    while (t < seconds)
    {
        const auto start = static_cast<int> (t * sr);
        const float freq = n % accentEvery == 0 ? 1500.0f : 1000.0f;
        for (int i = 0; i < static_cast<int> (0.03 * sr); ++i)
        {
            if (static_cast<size_t> (start + i) >= x.size())
                continue;
            const float tt = static_cast<float> (i) / static_cast<float> (sr);
            x[static_cast<size_t> (start + i)] += 0.8f * std::sin (2 * std::numbers::pi_v<float> * freq * tt)
                                                  * std::exp (-tt * 120);
        }
        t += 60 / bpm;
        ++n;
    }
    return x;
}

inline float midiFrequency (int midi) { return 440 * std::pow (2.0f, static_cast<float> (midi - 69) / 12); }

/** AnalysisTests.swift `notes`: sustained notes with a few harmonics, like a keyboard or guitar pad. */
inline std::vector<float> notes (const std::vector<int>& midi, double seconds)
{
    const double sr = analysisRate;
    const auto count = static_cast<int> (seconds * sr);
    std::vector<float> x (static_cast<size_t> (count), 0.0f);
    for (int m : midi)
    {
        const float f = midiFrequency (m);
        for (int h = 1; h <= 4; ++h)
        {
            const float amp = 0.15f / static_cast<float> (h);
            const float w = 2 * std::numbers::pi_v<float> * f * static_cast<float> (h) / static_cast<float> (sr);
            for (int i = 0; i < count; ++i)
                x[static_cast<size_t> (i)] += amp * std::sin (w * static_cast<float> (i));
        }
    }
    const auto fade = static_cast<int> (0.01 * sr);
    for (int i = 0; i < fade; ++i)
    {
        x[static_cast<size_t> (i)] *= static_cast<float> (i) / static_cast<float> (fade);
        x[static_cast<size_t> (count - 1 - i)] *= static_cast<float> (i) / static_cast<float> (fade);
    }
    return x;
}

inline void append (std::vector<float>& to, const std::vector<float>& tail) { to.insert (to.end(), tail.begin(), tail.end()); }

inline std::vector<float> progression (const std::vector<std::vector<int>>& chords, double seconds, int repeats = 1)
{
    std::vector<float> x;
    for (int r = 0; r < repeats; ++r)
        for (const auto& chord : chords)
            append (x, notes (chord, seconds));
    return x;
}

/** ChordAccuracyTests.swift `strum`: a short strum with decaying harmonics. */
inline std::vector<float> strum (const std::vector<int>& midiNotes, double tuning = 440, double seconds = 0.5)
{
    const double rate = analysisRate;
    std::vector<float> samples (static_cast<size_t> (seconds * rate), 0.0f);
    for (size_t string = 0; string < midiNotes.size(); ++string)
    {
        const auto start = static_cast<size_t> (static_cast<double> (string) * 0.009 * rate);
        const double frequency = tuning * std::pow (2.0, static_cast<double> (midiNotes[string] - 69) / 12);
        for (size_t i = start; i < samples.size(); ++i)
        {
            const double t = static_cast<double> (i - start) / rate;
            const double phase = 2 * std::numbers::pi * frequency * t;
            const double tone = std::sin (phase) + 0.6 * std::sin (2 * phase) + 0.4 * std::sin (3 * phase)
                                + 0.2 * std::sin (5 * phase);
            samples[i] += static_cast<float> (0.08 * std::exp (-3 * t) * tone);
        }
    }
    return samples;
}

/** The Swift tests' 64-bit LCG noise in -1…1 (`seed &* 6364136223846793005 &+ 1`). */
inline std::vector<float> lcgNoise (std::uint64_t seed, size_t count)
{
    std::vector<float> noise (count);
    for (auto& sample : noise)
    {
        seed = seed * 6364136223846793005ULL + 1;
        sample = static_cast<float> (seed >> 40) / 8388608 - 1;
    }
    return noise;
}

/** Swift `stride(from:to:by:)` over Double (start + i·step, no accumulation). */
inline std::vector<double> strideTo (double from, double to, double by)
{
    std::vector<double> values;
    for (int i = 0;; ++i)
    {
        const double value = from + i * by;
        if (value >= to)
            break;
        values.push_back (value);
    }
    return values;
}
} // namespace gc::test
