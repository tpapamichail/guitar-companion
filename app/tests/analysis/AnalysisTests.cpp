// Port of AnalysisTests.swift (TempoEstimatorTests, KeyEstimatorTests,
// ChordEstimatorTests, AnalysisSourceTests; MusicTheoryTests are in
// MusicTheoryTests.cpp) and SongAnalysisTests.swift `AudioAnalyzerFileTests`,
// plus SpectralFrames scaling checks for the vDSP → pffft change.
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "AnalysisSignals.h"

#include "gc/analysis/SpectralFrames.h"
#include "gc/analysis/TempoEstimator.h"

#include <cmath>
#include <numbers>
#include <vector>

using gc::test::analysisRate;

TEST_CASE ("SpectralFrames: frame layout matches the Swift helper", "[analysis][spectral]")
{
    const gc::SpectralFrames frames (1024, 221, 44100);
    CHECK (frames.binCount() == 512);
    CHECK (frames.frameCount (1023) == 0);
    CHECK (frames.frameCount (1024) == 1);
    CHECK (frames.frameCount (1024 + 221 * 3) == 4);
    CHECK (std::abs (frames.time (2) - (2 * 221 + 512) / 44100.0) < 1e-12);
    CHECK (std::abs (frames.frequency (3) - 3 * 44100.0 / 1024) < 1e-12);
}

TEST_CASE ("SpectralFrames: magnitudes use vDSP's 2/N scaling and keep DC only in bin 0", "[analysis][spectral]")
{
    constexpr int n = 512;
    const gc::SpectralFrames frames (n, n, 8000);
    // A bin-centred sine of amplitude A reads A/2 (Hann gain ½); a constant c reads c in bin 0.
    std::vector<float> signal (n);
    for (int i = 0; i < n; ++i)
        signal[static_cast<size_t> (i)] = 0.25f + 0.8f * static_cast<float> (std::sin (2 * std::numbers::pi * 32 * i / n))
                                          + 0.3f * (i % 2 == 0 ? 1.0f : -1.0f); // Nyquist: must not leak into bin 0
    int calls = 0;
    frames.forEachFrame (signal, [&] (int index, std::span<const float> magnitudes)
                         {
                             ++calls;
                             CHECK (index == 0);
                             REQUIRE (magnitudes.size() == static_cast<size_t> (n / 2));
                             CHECK (std::abs (magnitudes[0] - 0.25f) < 1e-4f);
                             CHECK (std::abs (magnitudes[32] - 0.4f) < 1e-4f);
                             CHECK (std::abs (magnitudes[31] - 0.2f) < 1e-4f); // Hann side bin: A/4
                             CHECK (magnitudes[100] < 1e-4f);
                         });
    CHECK (calls == 1);
}

TEST_CASE ("TempoEstimator: finds tempo and beat phase of a click track", "[analysis][tempo]")
{
    const auto [bpm, firstBeat] = GENERATE (table<double, double> ({ { 120.0, 0.25 }, { 90.0, 0.1 }, { 140.0, 0.4 }, { 75.0, 0.0 } }));
    CAPTURE (bpm, firstBeat);
    const auto estimate = gc::TempoEstimator::estimate (gc::test::clickTrack (bpm, firstBeat, 20), analysisRate);
    CAPTURE (estimate.bpm, estimate.firstBeat, estimate.confidence);
    CHECK (std::abs (estimate.bpm - bpm) < 0.6);
    const double period = 60 / bpm;
    const double phaseError = std::abs (std::remainder (estimate.firstBeat - firstBeat, period));
    CHECK (phaseError < 0.025);
    CHECK (estimate.confidence > 0.5);
}

TEST_CASE ("TempoEstimator: silence has no confident tempo", "[analysis][tempo]")
{
    const std::vector<float> silence (static_cast<size_t> (10 * analysisRate), 0.0f);
    CHECK (gc::TempoEstimator::estimate (silence, analysisRate).confidence < 0.2);
}
