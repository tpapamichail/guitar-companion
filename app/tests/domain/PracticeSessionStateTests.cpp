// PlaybackBookmark and RecordingBlock (from PracticeExperienceTests).
#include <catch2/catch_test_macros.hpp>

#include "SampleSong.h"
#include "gc/domain/PracticeSessionState.h"

TEST_CASE ("PracticeExperience: interrupted separation only restores the same song with stems", "[domain][session]")
{
    auto song = gc::test::sampleSong();
    const gc::PlaybackBookmark bookmark { song.id, 1.5, gc::LoopRegion::make (1, 2), true };
    CHECK_FALSE (bookmark.canRestore (&song));
    song.stems = { { gc::StemKind::vocals, "v.wav" } };
    CHECK (bookmark.canRestore (&song));
    CHECK_FALSE (bookmark.canRestore (nullptr));
    auto another = gc::test::sampleSong();
    another.stems = song.stems;
    CHECK_FALSE (bookmark.canRestore (&another));
}

TEST_CASE ("PracticeExperience: recording availability explains the loop", "[domain][session]")
{
    CHECK (gc::recordingBlockReason (true, true, false) == gc::RecordingBlock::loop);
    CHECK_FALSE (gc::recordingBlockReason (true, false, false).has_value());
    CHECK (gc::recordingBlockReason (true, false, true) == gc::RecordingBlock::saving);
    CHECK (gc::recordingBlockReason (false, false, false) == gc::RecordingBlock::noSong);
}
