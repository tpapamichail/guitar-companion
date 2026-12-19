// AppController analysis flows (port of AppModel+Analysis.swift): analysis in
// the background, corrections, metronome, count-in and the click file.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "AppControllerTestSupport.h"

using namespace gc;
using namespace gc::test;
using Catch::Matchers::WithinAbs;

namespace
{
SongAnalysis storedAnalysis (const std::string& folder, double bpm = 120)
{
    SongAnalysis analysis;
    analysis.stemsFolder = folder;
    analysis.detectedBPM = bpm;
    analysis.bpmConfidence = 0.9;
    analysis.detectedFirstBeat = 0.25;
    analysis.detectedKey = MusicalKey (9, true);
    analysis.keyConfidence = 0.8;
    return analysis;
}

std::vector<juce::File> clickFiles (const juce::File& directory)
{
    std::vector<juce::File> result;
    for (const auto& entry : juce::RangedDirectoryIterator (directory, false, "click-*", juce::File::findFiles))
        result.push_back (entry.getFile());
    return result;
}
} // namespace

TEST_CASE ("AppController analysis: a loaded song is analysed in the background and the result is saved", "[app][analysis]")
{
    AppFixture f;
    const auto song = f.addSeparatedSong ({ StemKind::vocals, StemKind::drums, StemKind::bass, StemKind::other });
    f.app().loadPlayer (song);
    CHECK (f.app().analysisInProgress());
    CHECK_FALSE (f.app().analysis().has_value());

    f.executor.drain();

    CHECK_FALSE (f.app().analysisInProgress());
    REQUIRE (f.app().analysis().has_value());
    CHECK (f.app().analysis()->stemsFolder == song.stemsFolder().value());
    CHECK (f.app().analysis()->version == SongAnalysis::currentVersion);
    REQUIRE (f.stored (song.id).analysis.has_value());
    CHECK (*f.stored (song.id).analysis == *f.app().analysis());
}

TEST_CASE ("AppController analysis: a current stored analysis is reused without analysing", "[app][analysis]")
{
    AppFixture f;
    auto song = f.addSeparatedSong();
    song.analysis = storedAnalysis (song.stemsFolder().value());
    f.app().save (song);

    f.app().loadPlayer (song);

    CHECK_FALSE (f.app().analysisInProgress());
    REQUIRE (f.app().analysis().has_value());
    CHECK (f.app().analysis()->detectedBPM == 120);
}

TEST_CASE ("AppController analysis: an analysis of other stems or an old version is redone and keeps corrections", "[app][analysis]")
{
    AppFixture f;
    auto song = f.addSeparatedSong ({ StemKind::vocals, StemKind::drums, StemKind::bass, StemKind::other });
    auto old = storedAnalysis ("stems/previous");
    old.bpmOverride = 100;
    old.keyOverride = MusicalKey (2, false);
    song.analysis = old;
    f.app().save (song);

    f.app().loadPlayer (song);
    CHECK (f.app().analysisInProgress());
    f.executor.drain();

    REQUIRE (f.app().analysis().has_value());
    CHECK (f.app().analysis()->stemsFolder == song.stemsFolder().value());
    CHECK (f.app().analysis()->bpmOverride == 100.0);
    CHECK (f.app().analysis()->keyOverride == MusicalKey (2, false));

    f.app().reanalyze();
    CHECK (f.app().analysisInProgress());
    f.executor.drain();
    CHECK (f.app().analysis()->bpmOverride == 100.0);
}

TEST_CASE ("AppController analysis: a result for a song that is no longer loaded is dropped", "[app][analysis]")
{
    AppFixture f;
    const auto song = f.addSeparatedSong();
    f.app().loadPlayer (song);
    REQUIRE (f.app().analysisInProgress());
    f.app().unloadPlayer();
    f.executor.drain();
    CHECK_FALSE (f.app().analysis().has_value());
    CHECK_FALSE (f.app().analysisInProgress());
    CHECK_FALSE (f.stored (song.id).analysis.has_value());
}

TEST_CASE ("AppController analysis: corrections are stored with the song", "[app][analysis]")
{
    double now = 10;
    AppFixture f ([&] (app::AppController::Options& options) { options.uptime = [&] { return now; }; });
    auto song = f.addSeparatedSong();
    song.analysis = storedAnalysis (song.stemsFolder().value());
    f.app().save (song);
    f.app().loadPlayer (song);

    f.app().setTempo (96);
    CHECK (f.stored (song.id).analysis->bpmOverride == 96.0);
    f.app().adjustTempo ([] (double bpm) { return bpm * 2; });
    CHECK (f.app().analysis()->bpmOverride == 192.0);
    f.app().followTempoChanges (true);
    CHECK_FALSE (f.app().analysis()->bpmOverride.has_value());

    for (double t : { 10.0, 10.6, 11.2, 11.8 })
    {
        now = t;
        f.app().tap();
    }
    CHECK (f.app().analysis()->bpmOverride == 100.0); // the tapped tempo, rounded

    f.app().setKey (MusicalKey (9, true)); // the detected key: no override
    CHECK_FALSE (f.app().analysis()->keyOverride.has_value());
    f.app().setKey (MusicalKey (4, false));
    CHECK (f.app().analysis()->keyOverride == MusicalKey (4, false));

    f.app().seek (1.1);
    f.app().setBeatOneAtPlayhead();
    CHECK (f.stored (song.id).analysis->firstBeatOverride.has_value());

    f.app().resetAnalysisCorrections();
    CHECK_FALSE (f.stored (song.id).analysis->hasCorrections());
}

TEST_CASE ("AppController analysis: the metronome writes the click file and plays it", "[app][analysis]")
{
    AppFixture f;
    auto song = f.addSeparatedSong();
    song.analysis = storedAnalysis (song.stemsFolder().value());
    f.app().save (song);
    const auto directory = f.paths.songDirectory (song.id);
    REQUIRE (directory.getChildFile ("click-old.wav").replaceWithText ("old"));

    f.app().loadPlayer (song);
    f.executor.drain();
    const auto expected = directory.getChildFile (juce::String (f.app().analysis()->clickTrackFileName()));
    CHECK (expected.existsAsFile());
    CHECK_FALSE (expected.withFileExtension ("wav.partial").exists());
    CHECK (clickFiles (directory) == std::vector<juce::File> { expected });

    f.app().setMetronome (true);
    CHECK (f.engine.metronomeEnabled());
    f.app().setClickVolume (2);
    CHECK (f.app().practice().clickVolume == 1.0f);
    CHECK (f.engine.clickVolume() == 1.0f);
    f.app().setCountIn (5);
    CHECK (f.app().practice().countInBars == 2);
    REQUIRE (f.engine.countIn().has_value());
    CHECK (f.engine.countIn()->beats == 8);
    f.app().setCountIn (0);
    CHECK_FALSE (f.engine.countIn().has_value());
    f.executor.advance (400);
    CHECK (f.stored (song.id).practice.metronome);

    // A tempo correction makes another click file and removes the old one.
    f.app().setTempo (90);
    f.executor.drain();
    const auto corrected = directory.getChildFile (juce::String (f.app().analysis()->clickTrackFileName()));
    CHECK (corrected != expected);
    CHECK (clickFiles (directory) == std::vector<juce::File> { corrected });
}

TEST_CASE ("AppController analysis: the transposition follows the practice pitch", "[app][analysis]")
{
    AppFixture f;
    const auto song = f.addSeparatedSong();
    f.app().loadPlayer (song);
    f.app().setPitch (-3);
    CHECK (f.app().transposition() == -3);
}
