// Port of AnalysisTests.swift (TempoEstimatorTests, KeyEstimatorTests,
// ChordEstimatorTests, AnalysisSourceTests; MusicTheoryTests are in
// MusicTheoryTests.cpp) and SongAnalysisTests.swift `AudioAnalyzerFileTests`,
// plus SpectralFrames scaling checks for the vDSP → pffft change.
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "AnalysisSignals.h"

#include "gc/analysis/ChordEstimator.h"
#include "gc/analysis/Chromagram.h"
#include "gc/analysis/KeyEstimator.h"
#include "gc/analysis/SpectralFrames.h"
#include "gc/analysis/TempoEstimator.h"

#include <cmath>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

using gc::test::analysisRate;
using gc::test::notes;
using gc::test::progression;

namespace
{
const std::vector<int> cMajor { 48, 60, 64, 67 }, fMajor { 41, 60, 65, 69 }, gMajor { 43, 59, 62, 67 };
const std::vector<int> aMinor { 45, 60, 64, 69 }, dMinor { 50, 62, 65, 69 }, eMajor { 40, 59, 64, 68 };

std::vector<std::optional<std::string>> names (const std::vector<gc::ChordSegment>& segments)
{
    std::vector<std::optional<std::string>> result;
    for (const auto& segment : segments)
        result.push_back (segment.chord ? std::optional (segment.chord->name()) : std::nullopt);
    return result;
}
} // namespace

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

TEST_CASE ("KeyEstimator: a major progression gives its tonic", "[analysis][key]")
{
    const auto audio = progression ({ cMajor, fMajor, gMajor, cMajor }, 1.5, 2);
    const auto estimate = gc::KeyEstimator::estimate (audio, analysisRate);
    CAPTURE (estimate.key.name(), estimate.confidence);
    CHECK (estimate.key == gc::MusicalKey (0, false));
    CHECK (estimate.confidence > 0.3);
}

TEST_CASE ("KeyEstimator: a harmonic minor progression is minor", "[analysis][key]")
{
    const auto audio = progression ({ aMinor, dMinor, eMajor, aMinor }, 1.5, 2);
    const auto estimate = gc::KeyEstimator::estimate (audio, analysisRate);
    CAPTURE (estimate.key.name());
    CHECK (estimate.key == gc::MusicalKey (9, true));
}

TEST_CASE ("KeyEstimator: silence has no key", "[analysis][key]")
{
    const std::vector<float> silence (static_cast<size_t> (3 * analysisRate), 0.0f);
    const auto estimate = gc::KeyEstimator::estimate (silence, analysisRate);
    CHECK (estimate.confidence == 0);
}

TEST_CASE ("Chromagram: estimates the tuning offset of a detuned track", "[analysis][chroma]")
{
    const auto [tuning, expected] = GENERATE (table<double, double> ({ { 449.0, 0.35 }, { 432.0, -0.318 }, { 440.0, 0.0 } }));
    CAPTURE (tuning);
    std::vector<float> audio;
    for (const auto& shape : { std::vector<int> { 45, 52, 57, 60, 64 }, std::vector<int> { 43, 47, 50, 55, 59, 67 } })
        gc::test::append (audio, gc::test::strum (shape, tuning, 1));
    const gc::Chromagram chroma (audio, analysisRate);
    CHECK (std::abs (chroma.tuning - expected) < 0.03);
    CHECK (chroma.frames.size() == chroma.times.size());
    CHECK (chroma.bassNotes.size() == chroma.times.size());
    CHECK (chroma.lowNotes.size() == chroma.times.size());
    CHECK (std::abs (chroma.hopSeconds - 4096 / analysisRate) < 1e-12);
}

TEST_CASE ("ChordEstimator: recognises a progression with boundaries", "[analysis][chords]")
{
    const auto audio = progression ({ cMajor, gMajor, aMinor, fMajor }, 2);
    const auto segments = gc::ChordEstimator::estimate (audio, analysisRate, std::nullopt);
    std::vector<gc::ChordSegment> named;
    for (const auto& segment : segments)
        if (segment.chord)
            named.push_back (segment);
    CHECK (names (named) == std::vector<std::optional<std::string>> { "C", "G", "Am", "F" });
    const double starts[] = { 0.0, 2, 4, 6 };
    for (size_t i = 0; i < std::min<size_t> (named.size(), 4); ++i)
    {
        CHECK (std::abs (named[i].start - starts[i]) < 0.5);
        CHECK (named[i].confidence > 0.2);
    }
}

TEST_CASE ("ChordEstimator: silence is no chord", "[analysis][chords]")
{
    std::vector<float> audio (static_cast<size_t> (3 * analysisRate), 0.0f);
    gc::test::append (audio, notes (cMajor, 3));
    const auto segments = gc::ChordEstimator::estimate (audio, analysisRate, std::nullopt);
    REQUIRE (! segments.empty());
    CHECK (! segments.front().chord.has_value());
    REQUIRE (segments.back().chord.has_value());
    CHECK (segments.back().chord->name() == "C");
}

TEST_CASE ("ChordEstimator: segments follow the beat grid when given", "[analysis][chords]")
{
    const auto audio = progression ({ cMajor, gMajor }, 2);
    const auto beats = gc::test::strideTo (0.0, 4.0, 0.5);
    const auto segments = gc::ChordEstimator::estimate (audio, analysisRate, beats);
    CHECK (names (segments) == std::vector<std::optional<std::string>> { "C", "G" });
    REQUIRE (segments.size() == 2);
    CHECK (std::abs (segments[1].start - 2.0) < 0.01);
}
