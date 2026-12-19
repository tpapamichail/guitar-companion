// Port of the model tests of MeterTests.swift (the estimator and audio tests
// belong to WP6a): manual grouping and downbeat, restoring corrections, count-in
// units and accents, and malformed subdivisions.
#include <catch2/catch_test_macros.hpp>

#include "gc/analysis/CountIn.h"
#include "gc/analysis/MetronomeBeat.h"
#include "gc/analysis/SongAnalysis.h"
#include "gc/persist/SongCodec.h"

#include <nlohmann/json.hpp>

#include <set>

using gc::Meter;
using gc::MeterEstimate;
using gc::SongAnalysis;

namespace
{
SongAnalysis grouped()
{
    SongAnalysis song;
    song.stemsFolder = "test";
    song.detectedBPM = 120;
    song.bpmConfidence = 1;
    song.detectedMeter = MeterEstimate { Meter::nine2223, 1, 2, 0.9 };
    return song;
}

SongAnalysis roundTrip (const SongAnalysis& analysis)
{
    return gc::persist::decodeSongAnalysis (nlohmann::json::parse (gc::persist::encodeSongAnalysis (analysis).dump()));
}
} // namespace

TEST_CASE ("MeterModel: manual grouping and downbeat persist and reset independently", "[analysis][meter]")
{
    auto song = grouped();
    const auto original = song.clickTrackFileName();
    CHECK (song.clickGrid (2.25).groups == std::set<int> { 3, 5, 7 });
    song.meterOverride = Meter::nine2232;
    CHECK (song.hasCorrections());
    CHECK (song.clickTrackFileName() != original);
    CHECK (song.clickGrid (2.25).groups == std::set<int> { 3, 5, 8 });
    song.setBeatOne (0.5);
    const auto saved = roundTrip (song);
    CHECK (saved == song);
    CHECK (saved.clickGrid (2.25).downbeats == std::set<int> { 2 });
    CHECK (gc::metronomeBeat (saved, 0.5)->isDownbeat());
    auto fresh = grouped();
    fresh.restoreCorrections (saved);
    CHECK ((fresh.meter() == Meter::nine2232 && fresh.clickOffset() == 2));
    fresh.resetCorrections();
    CHECK ((! fresh.hasCorrections() && fresh.meter() == Meter::nine2223));
    CHECK ((fresh.clickOffset() == 1 && fresh.clickTrackFileName() == original));
}

TEST_CASE ("MeterModel: an earlier analysis does not overwrite the new detection", "[analysis][meter]")
{
    auto old = grouped();
    old.version = 2;
    old.detectedMeter = std::nullopt;
    auto fresh = grouped();
    fresh.restoreCorrections (roundTrip (old));
    CHECK ((fresh.meter() == Meter::nine2223 && fresh.clickOffset() == 1));
    CHECK (SongAnalysis::currentVersion > old.version);
}

TEST_CASE ("MeterModel: count-in uses notated units and group accents", "[analysis][meter][countin]")
{
    const auto count = gc::CountIn (2, grouped()).starting (0);
    CHECK (count.frames (44100) == 198450);
    CHECK (count.beats == 18);
    CHECK (count.groups == std::set<int> { 2, 4, 6, 11, 13, 15 });
    CHECK (grouped().practiceBPM (0.75f, 1.0) == 90);
}

TEST_CASE ("MeterModel: changing meter keeps the user's marked beat one", "[analysis][meter]")
{
    auto song = grouped();
    song.setBeatOne (3.25);
    song.meterOverride = Meter::fourFour;
    CHECK (gc::metronomeBeat (song, 3.25)->isDownbeat());
    CHECK (song.clickGrid (4).downbeats.count (13) == 1);
}

TEST_CASE ("MeterModel: a reanalysis with finer subdivisions keeps the marked downbeat", "[analysis][meter]")
{
    auto old = grouped();
    old.detectedMeter = std::nullopt;
    old.setBeatOne (1.5);
    auto fresh = grouped();
    fresh.restoreCorrections (old);
    CHECK (gc::metronomeBeat (fresh, 1.5)->isDownbeat());
}

TEST_CASE ("MeterModel: a malformed subdivision cannot stop the click clock", "[analysis][meter]")
{
    auto song = grouped();
    song.detectedMeter = MeterEstimate { Meter::sixEight, -1, 0, 0 };
    CHECK (song.clickDivision() == 1);
    CHECK ((song.clickOffset() >= 0 && song.clickOffset() < 6));
}

TEST_CASE ("MeterModel: beats per bar selects the meter with that many units", "[analysis][meter]")
{
    auto song = grouped();
    song.setBeatsPerBar (3);
    CHECK ((song.meterOverride == Meter::threeFour && song.beatsPerBar() == 3));
    song.setBeatsPerBar (11); // no such meter: back to the detected one
    CHECK ((song.meterOverride == std::nullopt && song.meter() == Meter::nine2223));
    CHECK (song.meterConfidence() == 0.9);
}
