// Port of PracticeDataTests (PracticeDataTests.swift; WaveformTests belong to the
// waveform work package). Persistence is covered in SongCodecTests.
#include <catch2/catch_test_macros.hpp>

#include "SampleSong.h"

using gc::test::loop;

TEST_CASE ("PracticeData: new loop names are numbered sequentially", "[domain][practicedata]")
{
    auto song = gc::test::sampleSong();
    CHECK (song.nextLoopName ("Loop") == "Loop 1");
    song.loops = { gc::SavedLoop::make ("Loop 1", loop (0, 1)), gc::SavedLoop::make ("Solo", loop (2, 3)) };
    CHECK (song.nextLoopName ("Loop") == "Loop 2");
}

TEST_CASE ("PracticeData: practice settings defaults", "[domain][practicedata]")
{
    const gc::PracticeSettings settings;
    CHECK (settings.rate == 1);
    CHECK (settings.pitchSemitones == 0);
    CHECK_FALSE (settings.metronome);
    CHECK (settings.countInBars == 0);
    CHECK (settings.clickVolume == 0.8f);
}

TEST_CASE ("PracticeData: stems folder is the directory of the stems", "[domain][practicedata]")
{
    auto song = gc::test::sampleSong();
    CHECK_FALSE (song.stemsFolder().has_value());
    song.stems = { { gc::StemKind::vocals, "stems/abc/vocals.wav" }, { gc::StemKind::instrumental, "stems/abc/instrumental.wav" } };
    CHECK (song.stemsFolder() == "stems/abc");
    song.stems = { { gc::StemKind::vocals, "stems/b/vocals.wav" }, { gc::StemKind::drums, "stems/a/drums.wav" } };
    CHECK (song.stemsFolder() == "stems/a"); // the first path in sorted order
    song.stems = { { gc::StemKind::vocals, "vocals.wav" } };
    CHECK (song.stemsFolder() == "");
}

TEST_CASE ("StudioExperience: library shows the stem summary", "[domain][practicedata]")
{
    auto song = gc::test::sampleSong();
    CHECK (song.stemSummary().empty());
    CHECK_FALSE (song.hasStems());
    song.stems = { { gc::StemKind::instrumental, "i.wav" }, { gc::StemKind::vocals, "v.wav" } };
    CHECK (song.stemSummary() == std::vector<gc::StemKind> { gc::StemKind::vocals, gc::StemKind::instrumental });
    CHECK (song.hasStems());
}

TEST_CASE ("Take: effective volume", "[domain][take]")
{
    gc::Take take;
    CHECK (take.effectiveVolume() == 1);
    take.volume = -0.5f;
    CHECK (take.effectiveVolume() == 0);
    take.volume = 0.5f;
    take.isMuted = true;
    CHECK (take.effectiveVolume() == 0);
}

TEST_CASE ("Take: take names are numbered sequentially", "[domain][take]")
{
    auto song = gc::test::sampleSong();
    gc::Take take;
    take.name = "Take 1";
    song.takes = { take };
    CHECK (song.nextTakeName ("Take") == "Take 2");
}
