// Port of LyricsTests.swift plus the songbook line of ExtendedChordTests.swift
// `guideAndLyricsTransposeBothNotes`. `followsSampleRoundedSeeksPlaybackSpeedAndLoopWrap`
// needs the multitrack player and moves to the playback work package.
#include <catch2/catch_test_macros.hpp>

#include "gc/analysis/Lyrics.h"
#include "gc/library/LibraryStore.h"
#include "gc/persist/SongCodec.h"

#include "domain/SampleSong.h"
#include "support/AudioTestSupport.h"

#include <optional>
#include <string>
#include <vector>

GC_BEGIN_EXACT_FLOAT_COMPARE

using gc::Chord;
using gc::ChordSegment;
using gc::Lyrics;

namespace
{
std::vector<std::optional<double>> starts (const std::vector<Lyrics::Line>& lines)
{
    std::vector<std::optional<double>> result;
    for (const auto& line : lines)
        result.push_back (line.start);
    return result;
}

std::vector<std::string> texts (const std::vector<Lyrics::Line>& lines)
{
    std::vector<std::string> result;
    for (const auto& line : lines)
        result.push_back (line.text);
    return result;
}

std::vector<std::vector<std::string>> chords (const Lyrics::Line& line)
{
    std::vector<std::vector<std::string>> result;
    for (const auto& word : line.words)
        result.push_back (word.chords);
    return result;
}

std::vector<std::string> words (const Lyrics::Line& line)
{
    std::vector<std::string> result;
    for (const auto& word : line.words)
        result.push_back (word.text);
    return result;
}

using Starts = std::vector<std::optional<double>>;
using Texts = std::vector<std::string>;
using Chords = std::vector<std::vector<std::string>>;
} // namespace

TEST_CASE ("Lyrics: lyrics survive reopening and old songs still load", "[analysis][lyrics]")
{
    gc::test::TempDirectory dir;
    const auto db = dir / "library.sqlite";
    auto song = gc::test::sampleSong();
    const auto old = gc::persist::decodeSong (gc::persist::encodeSong (song));
    CHECK_FALSE (old.lyrics.has_value());
    song.lyrics = "[00:02.30] Hello";
    gc::LibraryStore (db).upsert (song);
    const auto songs = gc::LibraryStore (db).allSongs();
    REQUIRE (songs.size() == 1);
    CHECK (songs.front().lyrics == song.lyrics);
}

TEST_CASE ("Lyrics: handles metadata, repeated tags, offset and backward seeks", "[analysis][lyrics]")
{
    const Lyrics lyrics ("\xEF\xBB\xBF[ar:Test]\r\n[01:03.125][00:02.5] Ρεφρέν\r\n[00:04.25]Next\n[00:07]\n[offset:+250]");
    CHECK (starts (lyrics.lines()) == Starts { 2.25, 4, 6.75, 62.875 });
    CHECK (texts (lyrics.lines()) == Texts { "Ρεφρέν", "Next", "", "Ρεφρέν" });
    CHECK (lyrics.index (2) == std::nullopt);
    CHECK (lyrics.index (4) == 1u);
    CHECK (lyrics.index (8) == 2u);
    CHECK (lyrics.index (63) == 3u);
    CHECK (lyrics.index (2.25) == 0u);
}

TEST_CASE ("Lyrics: keeps translations and ignores enhanced tags", "[analysis][lyrics]")
{
    const Lyrics lyrics ("[00:00.1]<00:00.10>Hello <00:01.00>there\n[00:00.10]Γεια\n[offset:-100]");
    REQUIRE (lyrics.lines().size() == 1);
    CHECK (lyrics.lines().front().text == "Hello there\nΓεια");
    CHECK (lyrics.lines().front().start == 0.2);
}

TEST_CASE ("Lyrics: plain text and invalid tags never invent timings", "[analysis][lyrics]")
{
    const Lyrics lyrics ("[Verse]\nFirst\n\n[00:78]Last");
    CHECK_FALSE (lyrics.isSynced());
    CHECK (texts (lyrics.lines()) == Texts { "[Verse]", "First", "", "[00:78]Last" });
    CHECK (lyrics.index (42) == std::nullopt);
    CHECK (Lyrics ("[ar:Artist]\n[00:02.00]").lines().empty());
}

TEST_CASE ("Lyrics: songbook uses overlapping chords and keeps boundaries when transposed", "[analysis][lyrics]")
{
    const Lyrics lyrics ("[00:02]One two three four\n[00:06]Last\n[00:08]");
    const Chord c (0, false);
    const Chord am (9, true);
    const std::vector<ChordSegment> segments {
        { 0, 2, am, 1 },
        { 2, 4, c, 1 },
        { 4, 7, am, 0.4 },
        { 7, 8, std::nullopt, 0 },
        { 8, 10, c, 1 },
    };
    const auto rows = lyrics.songbook (segments, 10, 2);
    CHECK (starts (rows) == Starts { 0, 2, 6, 8 });
    REQUIRE (rows.size() == 4);
    CHECK (chords (rows[0]) == Chords { { "Bm" } });
    CHECK (words (rows[1]) == Texts { "One", "two", "three", "four" });
    CHECK (chords (rows[1]) == Chords { { "D" }, {}, { "≈Bm" }, {} });
    CHECK (chords (rows[2]) == Chords { { "≈Bm" } });
    CHECK (chords (rows[3]) == Chords { { "D" } });
    CHECK (Lyrics ("No timing").songbook (segments, 10, 0)[0].words.empty());
}

TEST_CASE ("Lyrics: songbook transposes slash chords with their bass", "[analysis][lyrics]")
{
    const ChordSegment segment { 0, 2, Chord (7, Chord::Quality::dominantSeventh, 11), 1 };
    const auto lines = Lyrics ("[00:00]One").songbook ({ segment }, 2, 2);
    REQUIRE (! lines.empty());
    REQUIRE (! lines.front().words.empty());
    CHECK (lines.front().words.front().chords == Texts { "A7/C#" });
}

TEST_CASE ("Lyrics: mixed input does not silently lose untimed lines", "[analysis][lyrics]")
{
    const Lyrics lyrics ("[ar:Band]\n[00:02]First\nSecond\n[00:04]Third");
    CHECK_FALSE (lyrics.isSynced());
    CHECK (texts (lyrics.lines()) == Texts { "First", "Second", "Third" });
}

TEST_CASE ("Lyrics: imports UTF-8 without changing the source and rejects oversize files", "[analysis][lyrics]")
{
    gc::test::TempDirectory dir;
    const auto file = dir / "song.lrc";
    const std::string text = "[00:02]Καλημέρα";
    REQUIRE (file.replaceWithData (text.data(), text.size()));
    CHECK (Lyrics::read (file) == text);
    CHECK (file.loadFileAsString().toStdString() == text);
    const std::string big (1'048'577, 'A');
    REQUIRE (file.replaceWithData (big.data(), big.size()));
    CHECK_THROWS_AS (Lyrics::read (file), gc::LyricsReadError);
}

TEST_CASE ("Lyrics: read rejects missing, non-UTF-8 and empty files", "[analysis][lyrics]")
{
    gc::test::TempDirectory dir;
    CHECK_THROWS_AS (Lyrics::read (dir / "missing.lrc"), gc::LyricsReadError);
    const auto latin1 = dir / "latin1.txt";
    const char bytes[] = { 'C', 'a', 'f', '\xE9' };
    REQUIRE (latin1.replaceWithData (bytes, sizeof (bytes)));
    CHECK_THROWS_AS (Lyrics::read (latin1), gc::LyricsReadError);
    const auto blank = dir / "blank.lrc";
    REQUIRE (blank.replaceWithText ("[ar:Artist]\n\n"));
    CHECK_THROWS_AS (Lyrics::read (blank), gc::LyricsReadError);
    const auto exact = dir / "exact.txt";
    std::string limit (Lyrics::maximumFileSize, 'A');
    REQUIRE (exact.replaceWithData (limit.data(), limit.size()));
    CHECK (Lyrics::read (exact).size() == Lyrics::maximumFileSize);
}

TEST_CASE ("Lyrics: preserves section labels in plain text", "[analysis][lyrics]")
{
    const Lyrics lyrics ("[Verse: Solo]\nFirst line\n[Chorus: All]\nSecond line");
    CHECK (texts (lyrics.lines()) == Texts { "[Verse: Solo]", "First line", "[Chorus: All]", "Second line" });
}

GC_END_EXACT_FLOAT_COMPARE
