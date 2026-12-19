// Port of PracticeDataTests.swift (`WaveformTests` suite, the waveform tests; its
// two domain tests are in tests/domain/PracticeDataTests.cpp).
#include <catch2/catch_test_macros.hpp>

#include "export/ExportTestSupport.h"
#include "gc/audio/AudioFileIO.h"
#include "gc/audio/Waveform.h"

#include <algorithm>
#include <cmath>

using gc::audio::Waveform;
using gc::test::TempDirectory;

TEST_CASE ("Waveform: peaks follow the signal envelope", "[audio][waveform]")
{
    TempDirectory dir;
    const auto file = dir / "w.wav";
    // first second silent, second second a 0.5 amplitude tone
    gc::test::writeTone (file, 2, 44100, 2, [] (juce::int64 i, double sr)
                         { return i < static_cast<juce::int64> (sr) ? 0.0f : gc::test::sine (0.5, 220, i, sr); });
    const auto peaks = Waveform::peaks (file, 100);
    REQUIRE (peaks.size() == 100);
    CHECK (std::all_of (peaks.begin(), peaks.begin() + 48, [] (float p) { return p < 0.001f; }));
    CHECK (std::all_of (peaks.begin() + 52, peaks.end(), [] (float p) { return std::abs (p - 0.5f) < 0.02f; }));
}

TEST_CASE ("Waveform: combined peaks of stems are bounded by one", "[audio][waveform]")
{
    TempDirectory dir;
    const auto a = dir / "a.wav", b = dir / "b.wav";
    gc::test::writeTone (a, 1, 44100, 2, [] (juce::int64, double) { return 0.8f; });
    gc::test::writeTone (b, 1, 44100, 2, [] (juce::int64, double) { return 0.7f; });
    const auto peaks = Waveform::peaks (std::vector { a, b }, 10);
    REQUIRE (peaks.size() == 10);
    CHECK (std::all_of (peaks.begin(), peaks.end(), [] (float p) { return p <= 1.0f && p > 0.99f; }));
}

TEST_CASE ("Waveform: rejects zero bins", "[audio][waveform]")
{
    TempDirectory dir;
    const auto file = dir / "w.wav";
    gc::test::writeTone (file, 0.5);
    CHECK (Waveform::peaks (file, 0).empty());
    CHECK (Waveform::peaks (std::vector<juce::File> {}, 10).empty());
}

TEST_CASE ("Waveform: mono files and the shortest of several files set the length", "[audio][waveform]")
{
    TempDirectory dir;
    const auto mono = dir / "mono.wav", longer = dir / "long.wav";
    gc::test::writeTone (mono, 1, 44100, 1, [] (juce::int64 i, double sr)
                         { return i < static_cast<juce::int64> (sr / 2) ? 0.25f : 0.0f; });
    gc::test::writeTone (longer, 3, 44100, 2, [] (juce::int64, double) { return 0.5f; });
    const auto peaks = Waveform::peaks (std::vector { mono, longer }, 4);
    REQUIRE (peaks.size() == 4);
    // Only the first second (the shorter file) counts: 0.75 in its first half, then 0.5.
    CHECK (std::abs (peaks[0] - 0.75f) < 1e-6f);
    CHECK (std::abs (peaks[1] - 0.75f) < 1e-6f);
    CHECK (std::abs (peaks[2] - 0.5f) < 1e-6f);
    CHECK (std::abs (peaks[3] - 0.5f) < 1e-6f);
}

TEST_CASE ("Waveform: an empty file gives silent bins and a missing file throws", "[audio][waveform]")
{
    TempDirectory dir;
    const auto empty = dir / "empty.wav";
    gc::audio::AudioFileIO::write (empty, juce::AudioBuffer<float> (2, 0), 44100, gc::audio::WriterSpec::scratch());
    CHECK (Waveform::peaks (empty, 3) == std::vector<float> (3, 0.0f));
    CHECK_THROWS_AS (Waveform::peaks (dir / "missing.wav", 3), std::runtime_error);
}
