#pragma once

#include "gc/domain/Song.h"

namespace gc::test
{
/** Port of TestSupport.swift `sampleSong`. */
inline Song sampleSong (std::string title = "Test Song", Date imported = Date::fromUnix (1000))
{
    Song song;
    song.id = Uuid::random();
    song.title = std::move (title);
    song.artist = "Synthetic Band";
    song.album = "Fixtures";
    song.durationSeconds = 3;
    song.sampleRate = 44100;
    song.sourceFileName = "source.wav";
    song.originalPath = "/Users/someone/Music/test.wav";
    song.dateImported = imported;
    return song;
}

inline LoopRegion loop (double start, double end) { return *LoopRegion::make (start, end); }
} // namespace gc::test
