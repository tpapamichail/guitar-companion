// Port of the estimator and audio tests of MeterTests.swift (the model tests
// are in MeterModelTests.cpp): accent patterns, pickups, subdivisions, bass and
// chord evidence, through MeterEstimator and through AudioAnalyzer.
#include <catch2/catch_test_macros.hpp>

#include "AnalysisSignals.h"

#include "gc/analysis/MeterEstimator.h"

#include <cmath>
#include <vector>

using gc::Meter;
using gc::MeterEstimator;

TEST_CASE ("MeterEstimator: short and silent input falls back", "[analysis][meter][estimator]")
{
    CHECK (! MeterEstimator::estimate ({ 0.0, 0.5 }, {}, std::nullopt, 44100, {}).has_value());
}

TEST_CASE ("MeterEstimator: the bass can mark the bar against even drums", "[analysis][meter][estimator]")
{
    const double sr = 8000;
    const auto beats = gc::test::strideTo (0.1, 14, 0.5);
    std::vector<float> drums (static_cast<size_t> (14 * sr), 0.0f);
    auto bass = drums;
    for (size_t i = 0; i < beats.size(); ++i)
        for (int j = 0; j < 240; ++j)
        {
            const auto frame = static_cast<size_t> (static_cast<int> (beats[i] * sr) + j);
            drums[frame] = std::sin (static_cast<float> (j) * 0.5f);
            if (i % 3 == 2)
                bass[frame] = std::sin (static_cast<float> (j) * 0.07f);
        }
    const auto result = MeterEstimator::estimate (beats, drums, std::span<const float> (bass), sr, {});
    REQUIRE (result.has_value());
    CHECK (result->meter == Meter::threeFour);
    CHECK (result->offset == 2);
}

TEST_CASE ("MeterEstimator: repeated chord changes can identify the downbeat", "[analysis][meter][estimator]")
{
    std::vector<gc::ChordSegment> chords;
    for (int i = 0; i < 8; ++i)
    {
        const double start = 2.0 * i;
        chords.push_back ({ start, start + 2, gc::Chord (i % 2 == 0 ? 0 : 7, false), 0.9 });
    }
    const auto beats = gc::test::strideTo (0.0, 16, 0.5);
    const std::vector<float> silence (128000, 0.0f);
    const auto found = MeterEstimator::estimate (beats, silence, std::nullopt, 8000, chords);
    REQUIRE (found.has_value());
    CHECK ((found->meter == Meter::fourFour && found->offset == 0));
}

TEST_CASE ("MeterEstimator: loud snare backbeats do not displace the kick", "[analysis][meter][estimator]")
{
    const double sr = 8000;
    const auto beats = gc::test::strideTo (0.1, 16, 0.5);
    std::vector<float> drums (static_cast<size_t> (16 * sr), 0.0f);
    for (size_t i = 0; i < beats.size(); ++i)
    {
        const auto beat = (i + 3) % 4;
        const double frequency = beat % 2 == 0 ? 70.0 : 1600.0;
        const double level = beat == 0 ? 0.65 : beat == 2 ? 0.35 : 0.95;
        for (int j = 0; j < 400; ++j)
            drums[static_cast<size_t> (static_cast<int> (beats[i] * sr) + j)] =
                static_cast<float> (level * std::sin (2 * std::numbers::pi * frequency * j / sr));
    }
    const auto result = MeterEstimator::estimate (beats, drums, std::nullopt, sr, {});
    REQUIRE (result.has_value());
    CHECK (result->meter == Meter::fourFour);
    CHECK (result->offset == 1);
}

TEST_CASE ("MeterEstimator: an alternating backbeat with weak contrast is not a confident duple meter",
           "[analysis][meter][estimator]")
{
    const auto beats = gc::test::strideTo (0.1, 16, 0.5);
    std::vector<float> signal (128000, 0.0f);
    for (size_t i = 0; i < beats.size(); ++i)
        for (int j = 0; j < 240; ++j)
        {
            const float level = i % 2 == 0 ? 0.8f : 0.68f;
            signal[static_cast<size_t> (static_cast<int> (beats[i] * 8000) + j)] = level * std::sin (static_cast<float> (j) * 0.5f);
        }
    const auto result = MeterEstimator::estimate (beats, signal, std::nullopt, 8000, {});
    CHECK ((result ? result->meter : Meter::fourFour) == Meter::fourFour);
    CHECK ((result ? result->confidence : 0) < 0.5);
}

TEST_CASE ("MeterEstimator: subdivide adds pickup ticks and stops before the end", "[analysis][meter][estimator]")
{
    CHECK (MeterEstimator::subdivide ({ 0.5, 1.0, 1.5 }, 1, 9) == std::vector<double> { 0.5, 1.0, 1.5 });
    const auto halves = MeterEstimator::subdivide ({ 0.3, 0.9, 1.5 }, 2, 1.75);
    const std::vector<double> expected { 0.0, 0.3, 0.6, 0.9, 1.2, 1.5 };
    REQUIRE (halves.size() == expected.size());
    for (size_t i = 0; i < expected.size(); ++i)
        CHECK (std::abs (halves[i] - expected[i]) < 1e-12);
    const auto ticks = MeterEstimator::subdivide ({ 0.31, 0.91, 1.51 }, 3, 2);
    REQUIRE (ticks.size() == 10); // one pickup tick (0.11; −0.09 is too early) + 3 × 3
    CHECK (std::abs (ticks[0] - 0.11) < 1e-12);
    CHECK (std::abs (ticks[9] - 1.91) < 1e-12);
}
