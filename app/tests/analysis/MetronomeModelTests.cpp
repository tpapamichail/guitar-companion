// Port of the pure grid and MetronomeBeat parts of MetronomeTests.swift. The
// player-level suites (`ClickTrackTests`, `MetronomePlaybackTests`) belong to WP5b;
// the assertions here that come from those tests use only SongAnalysis/CountIn.
#include <catch2/catch_test_macros.hpp>

#include "gc/analysis/CountIn.h"
#include "gc/analysis/MetronomeBeat.h"
#include "gc/analysis/SongAnalysis.h"

#include <cmath>
#include <set>
#include <vector>

using gc::Meter;
using gc::MeterEstimate;
using gc::MetronomeBeat;
using gc::SongAnalysis;

namespace
{
SongAnalysis grid()
{
    SongAnalysis a;
    a.stemsFolder = "job";
    a.detectedBPM = 120;
    a.bpmConfidence = 1;
    a.detectedFirstBeat = 0.25;
    return a;
}

std::vector<double> rounded (const std::vector<double>& values)
{
    std::vector<double> result;
    for (const auto value : values)
        result.push_back (std::round (value * 1e9) / 1e9);
    return result;
}
} // namespace

TEST_CASE ("MetronomeModel: visual click uses the corrected downbeat and bar length", "[analysis][metronome]")
{
    auto a = grid();
    a.setBeatsPerBar (3);
    a.bpmOverride = 60;
    a.setBeatOne (2.25);
    CHECK (gc::metronomeBeat (a, 0.25)->number == 2);
    CHECK (gc::metronomeBeat (a, 2.25)->isDownbeat());
    CHECK (gc::metronomeBeat (a, 4.25)->number == 3);
    CHECK (gc::metronomeBeat (a, 5.25)->number == 1);
    CHECK (gc::metronomeBeat (a, 2.35, 1.5f)->pulse > gc::metronomeBeat (a, 2.35, 0.5f)->pulse);
}

TEST_CASE ("MetronomeModel: the light is off before the first click", "[analysis][metronome]")
{
    const auto a = grid();
    CHECK (gc::metronomeBeat (a, 0.2) == std::nullopt);
    const auto first = gc::metronomeBeat (a, 0.25);
    REQUIRE (first.has_value());
    CHECK ((first->number == 1 && first->pulse == 1 && ! first->isCountingIn));
    CHECK (gc::metronomeBeat (a, 0.25, 0) == std::nullopt);
}

TEST_CASE ("MetronomeModel: beats count within the bar and the pulse decays in wall-clock time", "[analysis][metronome]")
{
    // 120 BPM, 4/4, beat one at index 1: half a beat at half speed is 0.5 s of real time.
    const auto beat = MetronomeBeat::at (2.25, 120, 4, 1, 0.5f, true);
    REQUIRE (beat.has_value());
    CHECK ((beat->number == 4 && beat->isCountingIn));
    CHECK (beat->pulse == 0);
    CHECK (MetronomeBeat::make (-1, 0.3, 4, 0, false) == MetronomeBeat { 4, 0, false });
    CHECK (MetronomeBeat::at (-0.1, 120, 4, 0, 1, false) == std::nullopt);
    CHECK (MetronomeBeat::at (1, 0, 4, 0, 1, false) == std::nullopt);
    CHECK (MetronomeBeat::at (1, 120, 0, 0, 1, false) == std::nullopt);
}

TEST_CASE ("MetronomeModel: the adaptive grid follows the detected beats", "[analysis][metronome]")
{
    // From MetronomePlaybackTests.adaptiveClickFollowsTheIrregularGridAfterSeeking.
    auto a = grid();
    a.detectedBeats = std::vector<double> { 0.25, 0.75, 1.25, 1.7, 2.1, 2.5, 2.9, 3.3, 3.7 };
    CHECK (a.followsTempoChanges());
    const auto clicks = a.clickGrid (4);
    CHECK (clicks.beats == *a.detectedBeats);
    CHECK (clicks.downbeats == std::set<int> { 0, 4, 8 });
    const auto light = gc::metronomeBeat (a, 2.1);
    REQUIRE (light.has_value());
    CHECK ((light->number == 1 && light->pulse == 1));
    CHECK (gc::metronomeBeat (a, 1.75)->number == 4);

    a.setBeatOne (1.72);
    CHECK (std::abs (a.firstBeat() - 0.27) < 1e-9);
    CHECK (rounded (a.beatTimes (2.5)) == std::vector<double> { 0.27, 0.77, 1.27, 1.72, 2.12 });
    CHECK (gc::metronomeBeat (a, 1.72)->isDownbeat());

    a.setFixedTempo (100);
    CHECK ((! a.followsTempoChanges() && a.bpm() == 100));
}

TEST_CASE ("MetronomeModel: count-in and displayed tempo use the loop entry tempo", "[analysis][metronome][countin]")
{
    // From MetronomePlaybackTests.countInAndDisplayedTempoUseTheLoopEntryTempo.
    auto a = grid();
    a.detectedBeats = std::vector<double> { 0.25, 0.75, 1.25, 1.75, 2.15, 2.55, 2.95, 3.35, 3.75 };
    CHECK (std::abs (a.practiceBPM (0.5f, 1.75) - 75) < 0.01);
    const auto count = gc::CountIn (1, a).starting (1.75);
    CHECK (std::abs (count.bpm - 150) < 1e-9);
    CHECK (count.frames (44100) == 70560);
    a.bpmOverride = 90;
    CHECK (a.practiceBPM (1, 1.75) == 90);
}

TEST_CASE ("MetronomeModel: a compound count-in clicks at the subdivision", "[analysis][metronome][countin]")
{
    // From MetronomePlaybackTests.compoundCountInLightsAndSoundShareTheSameSubdivision.
    auto song = grid();
    song.detectedMeter = MeterEstimate { Meter::sixEight, 0, 3, 1 };
    const auto count = gc::CountIn (1, song);
    CHECK ((count.beats == 6 && count.bpm == 360 && count.beatsPerBar == 6));
    CHECK (count.groups == std::set<int> { 3 });
    CHECK (count.starting (0) == count);
}

TEST_CASE ("MetronomeModel: a plain count-in keeps its tempo and at least one beat per bar", "[analysis][metronome][countin]")
{
    const auto count = gc::CountIn (4, 120, 0);
    CHECK ((count.beats == 4 && count.bpm == 120 && count.beatsPerBar == 1 && count.groups.empty()));
    CHECK (count.starting (3).bpm == 120);
    CHECK (count.frames (44100) == 88200);
}
