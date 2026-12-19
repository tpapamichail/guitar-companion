// Port of SongAnalysisTests.swift (`SongAnalysisTests`, `TapTempoTests`; the
// `AudioAnalyzerFileTests` suite belongs to WP6a), PracticeExperienceTests
// `practiceTempoAndChordFollowCorrectionsAndLoop`, and the golden click-track names
// computed by the Swift app (app/tools/swift-compat, golden/click-names.json).
#include <catch2/catch_test_macros.hpp>

#include "gc/analysis/SongAnalysis.h"
#include "gc/analysis/TapTempo.h"
#include "gc/persist/SongCodec.h"
#include "persist/GoldenFiles.h"

#include <nlohmann/json.hpp>

#include <cmath>
#include <set>
#include <vector>

using gc::Chord;
using gc::ChordSegment;
using gc::LoopRegion;
using gc::MusicalKey;
using gc::SongAnalysis;

namespace
{
SongAnalysis analysis (double bpm = 120, double firstBeat = 0.5)
{
    SongAnalysis a;
    a.stemsFolder = "stems/a";
    a.detectedBPM = bpm;
    a.bpmConfidence = 0.9;
    a.detectedFirstBeat = firstBeat;
    a.detectedKey = MusicalKey (7, false);
    a.keyConfidence = 0.8;
    a.chords = { ChordSegment { 0, 2, Chord (7, false), 0.7 }, ChordSegment { 2, 4, Chord (0, false), 0.6 } };
    return a;
}

bool hasPrefix (const std::string& text, const std::string& prefix) { return text.rfind (prefix, 0) == 0; }
bool hasSuffix (const std::string& text, const std::string& suffix)
{
    return text.size() >= suffix.size() && text.compare (text.size() - suffix.size(), suffix.size(), suffix) == 0;
}
} // namespace

TEST_CASE ("SongAnalysis: user corrections win over detection", "[analysis][songanalysis]")
{
    auto a = analysis();
    CHECK ((a.bpm() == 120 && a.key() == MusicalKey (7, false)));
    a.bpmOverride = 60;
    a.keyOverride = MusicalKey (4, true);
    a.firstBeatOverride = 0.1;
    CHECK ((a.bpm() == 60 && a.key()->shortName() == "Em" && a.firstBeat() == 0.1));
    a.resetCorrections();
    CHECK ((a.bpm() == 120 && a.firstBeat() == 0.5));
}

TEST_CASE ("SongAnalysis: beat grid and bar numbers", "[analysis][songanalysis]")
{
    const auto a = analysis (120, 0.25);
    const auto beats = a.beatTimes (2.3);
    CHECK (beats == std::vector<double> { 0.25, 0.75, 1.25, 1.75, 2.25 });
    CHECK ((a.isDownbeat (0) && ! a.isDownbeat (1) && a.isDownbeat (4)));
}

TEST_CASE ("SongAnalysis: setting beat one at a time keeps the tempo", "[analysis][songanalysis]")
{
    auto a = analysis (120, 0.25);
    a.setBeatOne (10.1);
    CHECK (std::abs (a.firstBeat() - 0.1) < 1e-9); // 10.1 mod 0.5
    CHECK (a.bpm() == 120);
}

TEST_CASE ("SongAnalysis: chord lookup by time", "[analysis][songanalysis]")
{
    const auto a = analysis();
    CHECK (a.chord (1)->chord->name() == "G");
    CHECK (a.chord (2)->chord->name() == "C");
    CHECK (a.chord (9) == std::nullopt);
}

TEST_CASE ("SongAnalysis: click track name changes with the grid", "[analysis][songanalysis]")
{
    auto a = analysis();
    const auto original = a.clickTrackFileName();
    CHECK ((hasPrefix (original, "click-") && hasSuffix (original, ".wav")));
    a.bpmOverride = 121;
    CHECK (a.clickTrackFileName() != original);
    a.bpmOverride = std::nullopt;
    CHECK (a.clickTrackFileName() == original);
    a.setBeatOne (1.0);
    CHECK (a.clickTrackFileName() != original);
}

TEST_CASE ("SongAnalysis: grid downbeats for the click track", "[analysis][songanalysis]")
{
    auto a = analysis (120, 0);
    a.setBeatOne (1.0); // beat index 2 starts a bar
    const auto grid = a.clickGrid (3);
    CHECK (grid.beats.size() == 6);
    CHECK (grid.downbeats == std::set<int> { 2 });
}

TEST_CASE ("SongAnalysis: persists with the song", "[analysis][songanalysis][persist]")
{
    // Exercises WP1's codec with an analysis that WP6b's editing produced.
    auto a = analysis();
    a.setBeatOne (1.3);
    const auto decoded = gc::persist::decodeSongAnalysis (nlohmann::json::parse (gc::persist::encodeSongAnalysis (a).dump()));
    CHECK (decoded == a);
}

TEST_CASE ("SongAnalysis: click track names match the Swift app", "[analysis][songanalysis][golden]")
{
    const auto rows = nlohmann::json::parse (gc::test::readGolden ("click-names.json"));
    REQUIRE (rows.size() >= 10);
    for (const auto& row : rows)
    {
        const auto a = gc::persist::decodeSongAnalysis (row.at ("analysis"));
        INFO (row.at ("analysis").dump());
        CHECK (a.bpm() == row.at ("bpm").get<double>());
        CHECK (a.firstBeat() == row.at ("firstBeat").get<double>());
        CHECK (a.clickDivision() == row.at ("clickDivision").get<int>());
        CHECK (a.clickOffset() == row.at ("clickOffset").get<int>());
        CHECK (a.clickTrackFileName() == row.at ("clickTrackFileName").get<std::string>());
    }
}

TEST_CASE ("TapTempo: averages recent taps and resets after a pause", "[analysis][taptempo]")
{
    gc::TapTempo tap;
    CHECK (tap.tap (0) == std::nullopt);
    CHECK (tap.tap (0.5) == std::nullopt); // needs three taps
    CHECK (std::abs (*tap.tap (1.0) - 120) < 0.01);
    CHECK (std::abs (*tap.tap (1.52) - 118.4) < 0.5);
    CHECK (tap.tap (5) == std::nullopt); // > 2 s gap starts over
}

TEST_CASE ("TapTempo: keeps only the last eight taps and restarts on a backwards clock", "[analysis][taptempo]")
{
    gc::TapTempo tap;
    // One slow interval, then eight fast ones: only the last eight taps count.
    tap.tap (0);
    for (int i = 0; i < 8; ++i)
        tap.tap (1.5 + 0.5 * i);
    CHECK (std::abs (*tap.tap (5.5) - 120) < 1e-9);
    CHECK (tap.tap (5.0) == std::nullopt); // earlier than the last tap
    CHECK (tap.tap (5.5) == std::nullopt);
}

TEST_CASE ("PracticeExperience: practice tempo and chord follow corrections and loop", "[analysis][songanalysis]")
{
    SongAnalysis a;
    a.stemsFolder = "a";
    a.detectedBPM = 120;
    a.bpmConfidence = 0.9;
    a.chords = { ChordSegment { 0, 2, Chord (0, false), 0.2 }, ChordSegment { 2, 4, Chord (7, false), 0.9 },
                 ChordSegment { 4, 6, Chord (5, false), 0.9 } };
    CHECK (a.practiceBPM (0.75f) == 90);
    a.bpmOverride = 100;
    CHECK (a.practiceBPM (1.25f) == 125);
    CHECK (a.nextChord (3, std::nullopt)->chord->name() == "F");
    CHECK (a.nextChord (3, LoopRegion::make (1, 4))->chord->name() == "C");
    CHECK (a.nextChord (3, LoopRegion::make (2, 4)) == std::nullopt);
    CHECK (gc::isUncertain (a.chords[0]));
    CHECK (! gc::isUncertain (a.chords[1]));
}
