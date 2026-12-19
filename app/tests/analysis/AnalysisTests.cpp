// Port of AnalysisTests.swift (TempoEstimatorTests, KeyEstimatorTests,
// ChordEstimatorTests, AnalysisSourceTests; MusicTheoryTests are in
// MusicTheoryTests.cpp) and SongAnalysisTests.swift `AudioAnalyzerFileTests`,
// plus SpectralFrames scaling checks for the vDSP → pffft change.
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "AnalysisSignals.h"
#include "support/AudioTestSupport.h"

#include "gc/analysis/AudioAnalyzer.h"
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

TEST_CASE ("AnalysisSource: rhythm uses drums and harmony avoids drums and vocals", "[analysis][analyzer]")
{
    using gc::StemKind;
    const std::vector<StemKind> six { StemKind::vocals, StemKind::drums, StemKind::bass, StemKind::guitar, StemKind::piano, StemKind::other };
    CHECK (gc::AudioAnalyzer::rhythmStems (six) == std::vector<StemKind> { StemKind::drums });
    CHECK (gc::AudioAnalyzer::harmonyStems (six) == std::vector<StemKind> { StemKind::bass, StemKind::guitar, StemKind::piano, StemKind::other });
    const std::vector<StemKind> two { StemKind::vocals, StemKind::instrumental };
    CHECK (gc::AudioAnalyzer::rhythmStems (two) == std::vector<StemKind> { StemKind::instrumental });
    CHECK (gc::AudioAnalyzer::harmonyStems (two) == std::vector<StemKind> { StemKind::instrumental });
    const std::vector<StemKind> vocalsOnly { StemKind::vocals };
    CHECK (gc::AudioAnalyzer::rhythmStems (vocalsOnly) == vocalsOnly);
    CHECK (gc::AudioAnalyzer::harmonyStems (vocalsOnly) == vocalsOnly);
}

TEST_CASE ("AudioAnalyzer: mono folds channels and sums files at the first file's length", "[analysis][analyzer]")
{
    gc::test::TempDirectory dir;
    const auto a = dir / "a.wav", b = dir / "b.wav";
    gc::test::writeTone (a, 1, 22050, 2, [] (juce::int64, double) { return 0.25f; });
    gc::test::writeTone (b, 2, 22050, 1, [] (juce::int64, double) { return 0.5f; });
    const auto mono = gc::AudioAnalyzer::mono ({ a, b });
    CHECK (mono.sampleRate == 22050);
    REQUIRE (mono.samples.size() == 22050);
    CHECK (std::abs (mono.samples.front() - 0.75f) < 1e-6f);
    CHECK (std::abs (mono.samples.back() - 0.75f) < 1e-6f);
    CHECK_THROWS (gc::AudioAnalyzer::mono ({ dir / "missing.wav" }));
}

TEST_CASE ("AudioAnalyzer: analyses stem files", "[analysis][analyzer]")
{
    gc::test::TempDirectory dir;
    const auto drums = dir / "drums.wav", other = dir / "other.wav";
    const double beat = 60.0 / 100;
    gc::test::writeTone (drums, 12, 44100, 2, [beat] (juce::int64 i, double sr)
                         {
                             const double t = static_cast<double> (i) / sr;
                             const double phase = std::fmod (t - 0.2, beat);
                             if (! (t >= 0.2 && phase < 0.03))
                                 return 0.0f;
                             return static_cast<float> (0.8 * std::sin (2 * std::numbers::pi * 1000 * phase) * std::exp (-phase * 120));
                         });
    // A minor triad pad throughout.
    gc::test::writeTone (other, 12, 44100, 2, [] (juce::int64 i, double sr)
                         {
                             const float t = static_cast<float> (i) / static_cast<float> (sr);
                             float sum = 0;
                             for (int m : { 57, 60, 64 })
                                 sum += 0.2f * std::sin (2 * std::numbers::pi_v<float> * 440 * std::pow (2.0f, static_cast<float> (m - 69) / 12) * t);
                             return sum;
                         });
    const auto result = gc::AudioAnalyzer::analyze ({ { gc::StemKind::drums, drums }, { gc::StemKind::other, other } }, "stems/x");
    CAPTURE (result.bpm());
    CHECK (std::abs (result.bpm() - 100) < 1);
    CHECK (std::any_of (result.chords.begin(), result.chords.end(),
                        [] (const gc::ChordSegment& s) { return s.chord && s.chord->name() == "Am"; }));
    REQUIRE (result.key().has_value());
    CHECK ((result.key()->tonic == 9 || result.key()->tonic == 0)); // A minor / C major share the notes
    CHECK ((result.stemsFolder == "stems/x" && result.version == gc::SongAnalysis::currentVersion));
}
