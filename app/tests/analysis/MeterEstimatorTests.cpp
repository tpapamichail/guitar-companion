// Port of the estimator and audio tests of MeterTests.swift (the model tests
// are in MeterModelTests.cpp): accent patterns, pickups, subdivisions, bass and
// chord evidence, through MeterEstimator and through AudioAnalyzer.
#include <catch2/catch_test_macros.hpp>

#include "AnalysisSignals.h"

#include "support/AudioTestSupport.h"

#include "gc/analysis/AudioAnalyzer.h"
#include "gc/analysis/MeterEstimator.h"
#include "gc/analysis/MetronomeBeat.h"

#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <set>
#include <string>
#include <vector>

using gc::Meter;
using gc::MeterEstimator;
using gc::SongAnalysis;

namespace
{
SongAnalysis analyse (int units, std::vector<int> accents, double period, int pickup, bool flat = false)
{
    gc::test::TempDirectory dir;
    const auto file = dir / "drums.wav";
    const int count = std::max (24, units * 5);
    gc::test::writeTone (file, count * period, 22050, 2, [=] (juce::int64 i, double rate)
                         {
                             const double time = static_cast<double> (i) / rate - 0.08;
                             if (time < 0)
                                 return 0.0f;
                             const auto n = static_cast<int> (time / period);
                             const double phase = time - n * period;
                             if (! (phase < 0.05))
                                 return 0.0f;
                             const int pos = (n + units - pickup) % units;
                             const bool accented = std::find (accents.begin(), accents.end(), pos) != accents.end();
                             const double level = flat ? 0.5 : pos == 0 ? 0.95 : accented ? 0.6 : 0.24;
                             return static_cast<float> (level * std::exp (-95 * phase) * std::sin (2 * std::numbers::pi * 450 * phase));
                         });
    return gc::AudioAnalyzer::analyze ({ { gc::StemKind::drums, file } }, "test");
}

std::set<int> strideSet (int from, int to, int by)
{
    std::set<int> values;
    for (int i = from; i < to; i += by)
        values.insert (i);
    return values;
}
} // namespace

TEST_CASE ("MeterEstimator: detects meter and pickup", "[analysis][meter][audio]")
{
    struct Pattern
    {
        int units;
        std::vector<int> accents;
        std::string label;
    };
    const auto pattern = GENERATE (values<Pattern> ({ { 2, {}, "2/4" }, { 3, {}, "3/4" }, { 4, {}, "4/4" }, { 5, { 3 }, "5/4 · 3+2" },
                                                      { 6, { 3 }, "6/8 · 3+3" }, { 7, { 3, 5 }, "7/8 · 3+2+2" },
                                                      { 9, { 2, 4, 6 }, "9/8 · 2+2+2+3" }, { 9, { 2, 4, 7 }, "9/8 · 2+2+3+2" },
                                                      { 9, { 3, 6 }, "9/8 · 3+3+3" }, { 12, { 3, 6, 9 }, "12/8 · 3+3+3+3" } }));
    CAPTURE (pattern.label);
    const auto song = analyse (pattern.units, pattern.accents, 0.38, 1);
    CHECK (gc::meterLabel (song.meter()) == pattern.label);
    CHECK (song.meterConfidence() > 0.5);
    CHECK (song.beatsPerBar() == pattern.units);
    const auto grid = song.clickGrid (8);
    CHECK (grid.downbeats == strideSet (1, static_cast<int> (grid.beats.size()), pattern.units));
    const auto light = gc::metronomeBeat (song, 0.47);
    CHECK ((light.has_value() && light->isDownbeat()));
}

TEST_CASE ("MeterEstimator: no accents does not invent a confident meter", "[analysis][meter][audio]")
{
    const auto song = analyse (4, {}, 0.5, 0, true);
    CHECK (song.meter() == Meter::fourFour);
    CHECK (song.meterConfidence() < 0.3);
    CHECK (song.clickGrid (4).downbeats == std::set<int> { 0, 4 });
}

TEST_CASE ("MeterEstimator: a fast compound meter recovers the eighth notes", "[analysis][meter][audio]")
{
    const auto song = analyse (6, { 3 }, 0.18, 0);
    CHECK (song.meter() == Meter::sixEight);
    CHECK (std::all_of (song.chords.begin(), song.chords.end(), [] (const gc::ChordSegment& s) { return ! s.chord; }));
    const auto grid = song.clickGrid (4.3);
    CHECK (grid.beats.size() == 24);
    CHECK (grid.downbeats == std::set<int> { 0, 6, 12, 18 });
    CHECK (grid.groups == std::set<int> { 3, 9, 15, 21 });
    for (size_t i = 0; i < grid.beats.size(); ++i)
    {
        CAPTURE (i);
        CHECK (std::abs (grid.beats[i] - (0.08 + static_cast<double> (i) * 0.18)) < 0.025);
        const auto light = gc::metronomeBeat (song, grid.beats[i] + 0.001);
        CHECK ((light.has_value() && light->number == static_cast<int> (i % 6) + 1));
    }
}

TEST_CASE ("MeterEstimator: a secondary third beat still identifies four-four", "[analysis][meter][audio]")
{
    const auto song = analyse (4, { 2 }, 0.5, 1);
    CHECK (song.meter() == Meter::fourFour);
    CHECK (song.clickOffset() == 1);
}

TEST_CASE ("MeterEstimator: recovers fast grouped pulses", "[analysis][meter][audio]")
{
    struct Case
    {
        int units;
        std::vector<int> accents;
        Meter expected;
    };
    const auto c = GENERATE (values<Case> ({ { 7, { 2, 4 }, Meter::seven223 }, { 9, { 2, 4, 6 }, Meter::nine2223 },
                                             { 9, { 2, 4, 7 }, Meter::nine2232 }, { 12, { 3, 6, 9 }, Meter::twelveEight } }));
    CAPTURE (c.units, gc::toString (c.expected));
    const auto song = analyse (c.units, c.accents, 0.21, 0);
    CHECK (song.meter() == c.expected);
    const auto clicks = song.clickGrid (c.units * 5 * 0.21);
    CHECK (clicks.beats.size() == static_cast<size_t> (c.units * 5));
    CHECK (clicks.downbeats == strideSet (0, c.units * 5, c.units));
}

TEST_CASE ("MeterEstimator: quarter-note BPM matches the quarter-note clicks", "[analysis][meter][audio]")
{
    const auto song = analyse (2, {}, 0.38, 1);
    CHECK (std::abs (song.practiceBPM (1, 1) - 60 / 0.38) < 1);
}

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
