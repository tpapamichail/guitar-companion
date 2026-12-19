// Port of AdaptiveBeatTests.swift: the beat tracker on synthetic drum stems
// (through AudioAnalyzer), on noise and on a hand-made envelope, plus the
// beat-map editing rules that the suite checks on a stored analysis.
#include <catch2/catch_test_macros.hpp>

#include "AnalysisSignals.h"

#include "support/AudioTestSupport.h"

#include "gc/analysis/AudioAnalyzer.h"
#include "gc/analysis/BeatTracker.h"
#include "gc/analysis/MetronomeBeat.h"
#include "gc/analysis/TempoEstimator.h"
#include "gc/persist/SongCodec.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <set>
#include <vector>

using gc::SongAnalysis;

namespace
{
/** Record the expected beat positions independently of the analyser. */
SongAnalysis analyse (const std::vector<double>& beats, const std::set<size_t>& missing = {}, bool subdivisions = false)
{
    gc::test::TempDirectory dir;
    const auto drums = dir / "drums.wav";
    const double rate = 44100.0;
    std::vector<float> samples (static_cast<size_t> ((beats.back() + 0.2) * rate), 0.0f);
    const auto hit = [&] (double time, float level)
    {
        const auto start = static_cast<size_t> (std::llround (time * rate));
        for (size_t i = 0; i < 1200; ++i)
        {
            const float t = static_cast<float> (i) / static_cast<float> (rate);
            samples[start + i] += level * std::sin (2 * std::numbers::pi_v<float> * 1000 * t) * std::exp (-120 * t);
        }
    };
    for (size_t i = 0; i < beats.size(); ++i)
    {
        if (! missing.contains (i))
            hit (beats[i], i % 4 == 0 ? 0.9f : 0.6f);
        if (subdivisions && i > 0)
            hit ((beats[i - 1] + beats[i]) / 2, 0.08f);
    }
    gc::test::writeTone (drums, static_cast<double> (samples.size()) / rate, rate, 2,
                         [&samples] (juce::int64 i, double) { return samples[static_cast<size_t> (i)]; });
    return gc::AudioAnalyzer::analyze ({ { gc::StemKind::drums, drums } }, "stems/test");
}

SongAnalysis variable()
{
    SongAnalysis song;
    song.stemsFolder = "test";
    song.detectedBPM = 120;
    song.bpmConfidence = 1;
    song.detectedFirstBeat = 0.1;
    song.detectedBeats = std::vector<double> { 0.1, 0.6, 1.1, 1.5, 1.9, 2.3, 2.7, 3.1, 3.5, 3.9 };
    return song;
}

double maxError (const std::vector<double>& found, const std::vector<double>& expected)
{
    double worst = 0;
    for (size_t i = 0; i < std::min (found.size(), expected.size()); ++i)
        worst = std::max (worst, std::abs (found[i] - expected[i]));
    return worst;
}
} // namespace

TEST_CASE ("AdaptiveBeat: follows tempo changes through missing hits", "[analysis][beats][audio]")
{
    std::vector<double> beats { 0.2 };
    for (int i = 0; i < 48; ++i)
        beats.push_back (beats.back() + (i < 16 ? 0.5 : (i < 32 ? 0.42 : 0.56)));
    const auto result = analyse (beats, { 7, 23, 24 }, true);
    const auto grid = result.clickGrid (beats.back() + 0.2);
    REQUIRE (grid.beats.size() == beats.size());
    CHECK (maxError (grid.beats, beats) < 0.025);
    std::set<int> downbeats;
    for (int i = 0; i < static_cast<int> (beats.size()); i += 4)
        downbeats.insert (i);
    CHECK (grid.downbeats == downbeats);
    for (size_t index = 0; index < beats.size(); ++index)
    {
        CAPTURE (index);
        const auto light = gc::metronomeBeat (result, beats[index] + 0.025);
        REQUIRE (light.has_value());
        CHECK ((light->number == static_cast<int> (index % 4) + 1 && light->pulse > 0.65));
    }
}

TEST_CASE ("AdaptiveBeat: follows a gradual accelerando and ritardando", "[analysis][beats][audio]")
{
    std::vector<double> beats { 0.15 };
    for (int i = 0; i < 60; ++i)
        beats.push_back (beats.back() + 0.43 + static_cast<double> (std::abs (30 - i)) * 0.005);
    const auto result = analyse (beats);
    const auto found = result.beatTimes (beats.back() + 0.2);
    REQUIRE (found.size() == beats.size());
    CHECK (maxError (found, beats) < 0.025);
}

TEST_CASE ("AdaptiveBeat: a manual downbeat moves the whole map and a tempo override can be reset", "[analysis][beats]")
{
    auto song = variable();
    const auto file = song.clickTrackFileName();
    song.setBeatOne (1.55);
    const auto grid = song.clickGrid (2.4);
    REQUIRE (grid.beats.size() == 6);
    CHECK (grid.downbeats == std::set<int> { 3 });
    CHECK (std::abs (grid.beats[1] - 0.65) < 1e-8);
    CHECK (std::abs (grid.beats[4] - 1.95) < 1e-8);
    CHECK (gc::metronomeBeat (song, 1.55)->number == 1);
    CHECK (song.clickTrackFileName() != file);
    song.bpmOverride = 60;
    CHECK (song.beatTimes (2.4).size() == 3);
    song.resetCorrections();
    CHECK (song.clickTrackFileName() == file);
    CHECK (song.beatTimes (1.5) == std::vector<double> { 0.1, 0.6, 1.1 });
    song.setBeatOne (1.35);
    const auto times = song.beatTimes (2);
    CHECK (std::all_of (times.begin(), times.end(), [] (double t) { return t >= 0; }));
    CHECK (gc::metronomeBeat (song, 1.35)->number == 1);
    CHECK (song.clickGrid (2).downbeats == std::set<int> { 2 });
}

TEST_CASE ("AdaptiveBeat: the map survives persistence and changes the cache key", "[analysis][beats]")
{
    auto song = variable();
    const auto file = song.clickTrackFileName();
    (*song.detectedBeats)[3] = 1.54;
    CHECK (song.clickTrackFileName() != file);
    const auto roundTrip = [] (const SongAnalysis& analysis)
    { return gc::persist::decodeSongAnalysis (nlohmann::json::parse (gc::persist::encodeSongAnalysis (analysis).dump())); };
    CHECK (roundTrip (song) == song);
    song.detectedBeats.reset();
    song.version = 1;
    const auto old = roundTrip (song);
    CHECK (old.version < SongAnalysis::currentVersion);
    CHECK (old.beatTimes (1.8) == std::vector<double> { 0.1, 0.6, 1.1, 1.6 });
}

TEST_CASE ("AdaptiveBeat: silence and sparse hits keep the constant fallback", "[analysis][beats][audio]")
{
    const auto song = analyse ({ 0.1, 4.1, 8.1 });
    CHECK (! song.detectedBeats.has_value());
    CHECK (song.beatTimes (8).size() > 5);
}

TEST_CASE ("AdaptiveBeat: missing hits reduce confidence", "[analysis][beats][audio]")
{
    const auto song = analyse (gc::test::strideTo (0.2, 12, 0.5), { 3, 4, 10, 14, 17 });
    CHECK (song.detectedBeats.has_value());
    CHECK (song.bpmConfidence < 0.9);
}

TEST_CASE ("AdaptiveBeat: switching to a fixed tempo and back preserves other corrections", "[analysis][beats]")
{
    auto song = variable();
    song.setBeatOne (1.55);
    const auto before = song.clickGrid (4);
    song.setFixedTempo (song.detectedBPM);
    CHECK (! song.followsTempoChanges());
    CHECK (std::abs (song.practiceBPM (1, 1.55) - 120) < 0.01);
    song.bpmOverride.reset();
    CHECK (song.followsTempoChanges());
    CHECK (song.clickGrid (4).beats == before.beats);
    CHECK (song.clickGrid (4).downbeats == before.downbeats);
    CHECK (std::abs (song.practiceBPM (1, 1.55) - 150) < 0.01);
}

TEST_CASE ("AdaptiveBeat: unpulsed noise does not create an adaptive map", "[analysis][beats]")
{
    const auto noise = gc::test::lcgNoise (1234, 12 * 44100);
    const auto result = gc::TempoEstimator::estimate (noise, 44100);
    CHECK (! result.beats.has_value());
    CHECK (result.confidence < 0.5);
}

TEST_CASE ("AdaptiveBeat: a weak early fill at the end does not add an extra beat", "[analysis][beats]")
{
    std::vector<float> envelope (1600, 0.0f);
    for (size_t index = 100; index < 1600; index += 100)
        envelope[index] = 1;
    envelope[1583] = 0.35f;
    const auto result = gc::BeatTracker::track (envelope, 200, 0, 8);
    REQUIRE (result.has_value());
    REQUIRE (result->beats.has_value());
    CHECK (*result->beats == gc::test::strideTo (0.0, 8.0, 0.5));
}
