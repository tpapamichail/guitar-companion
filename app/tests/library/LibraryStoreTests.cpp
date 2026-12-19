// Port of LibraryStoreTests.swift (LibraryStoreTests) and PracticeStatsTests.swift
// (PracticeSessionStoreTests), plus the column encodings of plan §4.1.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "domain/SampleSong.h"
#include "gc/domain/MixerState.h"
#include "gc/library/LibraryStore.h"
#include "gc/persist/SongCodec.h"
#include "library/LibraryTestSupport.h"

#include <limits>

using gc::Date;
using gc::LibraryStore;
using gc::PracticeSession;
using gc::Song;
using gc::StemKind;
using gc::Uuid;

namespace
{
/** PracticeStatsTests.swift `day`: 18:00 on 2026-03-11 (UTC+2) plus `days`. */
Date day (int days)
{
    return gc::Calendar::fixedOffset (2 * 3600, 2).addingDays (gc::Calendar::fixedOffset (2 * 3600, 2).date (2026, 3, 11, 18), days);
}

/** The schema exactly as the Swift app's `LibraryStore.init` creates it. */
const std::vector<std::vector<std::string>> swiftSchema {
    { "table", "songs",
      "CREATE TABLE songs (\n    id TEXT PRIMARY KEY,\n    title TEXT NOT NULL,\n    artist TEXT NOT NULL,\n"
      "    date_imported REAL NOT NULL,\n    last_practiced REAL,\n    favorite INTEGER NOT NULL DEFAULT 0,\n"
      "    document BLOB NOT NULL\n)" },
    { "index", "sqlite_autoindex_songs_1", "NULL" },
    { "table", "practice_sessions",
      "CREATE TABLE practice_sessions (\n    id TEXT PRIMARY KEY,\n    song_id TEXT,\n    start REAL NOT NULL,\n"
      "    seconds REAL NOT NULL\n)" },
    { "index", "sqlite_autoindex_practice_sessions_1", "NULL" },
    { "index", "practice_sessions_start", "CREATE INDEX practice_sessions_start ON practice_sessions(start)" },
};
} // namespace

TEST_CASE ("LibraryStore: saved song survives reopening the database", "[library][store]")
{
    gc::test::TempDir dir;
    const auto db = dir.child ("library.sqlite");
    auto song = gc::test::sampleSong();
    song.stems = { { StemKind::vocals, "stems/a/vocals.wav" }, { StemKind::instrumental, "stems/a/instrumental.wav" } };
    song.mixer = gc::MixerState ({ StemKind::vocals, StemKind::instrumental });
    song.mixer->operator[] (StemKind::vocals).volume = 0.3f;
    song.separation = gc::SeparationRecord { "zfturbo-vocals-v1", "ZF", gc::QualityTier::balanced, Date::fromUnix (5), 3.2 };
    {
        LibraryStore store (db);
        store.upsert (song);
    }
    const LibraryStore reopened (db);
    CHECK (reopened.allSongs() == std::vector<Song> { song });
}

TEST_CASE ("LibraryStore: upsert replaces an existing song", "[library][store]")
{
    gc::test::TempDir dir;
    LibraryStore store (dir.child ("l.sqlite"));
    auto song = gc::test::sampleSong();
    store.upsert (song);
    song.isFavorite = true;
    store.upsert (song);
    CHECK (store.allSongs() == std::vector<Song> { song });
}

TEST_CASE ("LibraryStore: songs are listed newest first", "[library][store]")
{
    gc::test::TempDir dir;
    LibraryStore store (dir.child ("l.sqlite"));
    store.upsert (gc::test::sampleSong ("Old", Date::fromUnix (1)));
    store.upsert (gc::test::sampleSong ("New", Date::fromUnix (2)));
    const auto songs = store.allSongs();
    REQUIRE (songs.size() == 2);
    CHECK (songs[0].title == "New");
    CHECK (songs[1].title == "Old");
}

TEST_CASE ("LibraryStore: delete removes the song", "[library][store]")
{
    gc::test::TempDir dir;
    LibraryStore store (dir.child ("l.sqlite"));
    const auto song = gc::test::sampleSong();
    store.upsert (song);
    store.upsert (gc::test::sampleSong ("Other"));
    store.deleteSong (song.id);
    const auto songs = store.allSongs();
    REQUIRE (songs.size() == 1);
    CHECK (songs[0].title == "Other");
}

TEST_CASE ("LibraryStore: a title with quotes is stored safely", "[library][store]")
{
    gc::test::TempDir dir;
    LibraryStore store (dir.child ("l.sqlite"));
    const auto song = gc::test::sampleSong ("Don't'); DROP TABLE songs;--");
    store.upsert (song);
    const auto songs = store.allSongs();
    REQUIRE (songs.size() == 1);
    CHECK (songs[0].title == song.title);
}

TEST_CASE ("LibraryStore: creates the Swift app's schema in WAL mode", "[library][store]")
{
    gc::test::TempDir dir;
    const auto file = dir.child ("library.sqlite");
    {
        LibraryStore store (file);
    }
    gc::test::RawDatabase raw (file);
    CHECK (raw.rows ("SELECT type, name, sql FROM sqlite_master ORDER BY rowid") == swiftSchema);
    CHECK (raw.rows ("PRAGMA journal_mode") == std::vector<std::vector<std::string>> { { "wal" } });
}

TEST_CASE ("LibraryStore: reopening an existing library keeps its rows", "[library][store]")
{
    gc::test::TempDir dir;
    const auto file = dir.child ("library.sqlite");
    const auto song = gc::test::sampleSong();
    {
        LibraryStore store (file);
        store.upsert (song);
    }
    LibraryStore again (file);
    LibraryStore third (file); // a second connection on the same file works too
    CHECK (third.allSongs() == std::vector<Song> { song });
}

TEST_CASE ("LibraryStore: columns use the Swift app's encodings", "[library][store]")
{
    gc::test::TempDir dir;
    const auto file = dir.child ("library.sqlite");
    auto plain = gc::test::sampleSong ("Plain", Date::fromUnix (1234.5));
    auto practiced = gc::test::sampleSong ("Practiced", Date::fromUnix (2000));
    practiced.isFavorite = true;
    practiced.lastPracticed = Date::fromUnix (3000.25);
    {
        LibraryStore store (file);
        store.upsert (plain);
        store.upsert (practiced);
    }
    gc::test::RawDatabase raw (file);
    const auto rows = raw.rows ("SELECT id, title, artist, typeof(date_imported), typeof(last_practiced), favorite, "
                                "typeof(document), document FROM songs ORDER BY date_imported");
    REQUIRE (rows.size() == 2);
    CHECK (rows[0] == std::vector<std::string> { plain.id.upperString(), "Plain", "Synthetic Band", "real", "null", "0",
                                                 "blob", gc::persist::encodeSongDocument (plain) });
    CHECK (rows[1][0] == practiced.id.upperString());
    CHECK (rows[1][4] == "real");
    CHECK (rows[1][5] == "1");
    // songs.date_imported and last_practiced are Unix seconds.
    CHECK (raw.real ("SELECT date_imported FROM songs WHERE title = 'Plain'") == 1234.5);
    CHECK (raw.real ("SELECT last_practiced FROM songs WHERE title = 'Practiced'") == 3000.25);
}

TEST_CASE ("LibraryStore: rows whose document no longer decodes are skipped", "[library][store]")
{
    gc::test::TempDir dir;
    const auto file = dir.child ("library.sqlite");
    const auto song = gc::test::sampleSong();
    {
        LibraryStore store (file);
        store.upsert (song);
    }
    {
        gc::test::RawDatabase raw (file);
        raw.exec ("INSERT INTO songs (id, title, artist, date_imported, last_practiced, favorite, document) VALUES "
                  "('00000000-0000-4000-8000-000000000001', 'Broken', '', 5000, NULL, 0, CAST('{\"id\":1}' AS BLOB)), "
                  "('00000000-0000-4000-8000-000000000002', 'Garbage', '', 6000, NULL, 0, X'00FF10')");
    }
    LibraryStore store (file);
    CHECK (store.allSongs() == std::vector<Song> { song });
}

TEST_CASE ("LibraryStore: an unopenable path throws", "[library][store]")
{
    gc::test::TempDir dir;
    CHECK_THROWS_AS (LibraryStore (dir.child ("missing-folder/library.sqlite")), gc::LibraryStoreError);
    try
    {
        LibraryStore store (dir.file()); // a directory
        FAIL ("expected an error");
    }
    catch (const gc::LibraryStoreError& error)
    {
        CHECK_THAT (error.what(), Catch::Matchers::StartsWith ("Library database error: "));
    }
}

// PracticeSessionStoreTests.sessionsPersistAndFilterByDate
TEST_CASE ("LibraryStore: practice sessions persist and filter by date", "[library][store][sessions]")
{
    gc::test::TempDir dir;
    const auto url = dir.child ("library.sqlite");
    const auto first = PracticeSession::make (Uuid::random(), day (-3), 120);
    const auto second = PracticeSession::make (std::nullopt, day (0), 30.5);
    {
        LibraryStore store (url);
        store.record (first);
        store.record (second);
    }
    const LibraryStore store (url);
    CHECK (store.sessions() == std::vector<PracticeSession> { first, second });
    CHECK (store.sessions (day (-1)) == std::vector<PracticeSession> { second });
}

TEST_CASE ("LibraryStore: practice session start uses the reference-date epoch", "[library][store][sessions]")
{
    gc::test::TempDir dir;
    const auto file = dir.child ("library.sqlite");
    const auto songID = Uuid::random();
    const auto session = PracticeSession::make (songID, Date::fromUnix (978307200.0 + 1000.5), 42.25);
    const auto ancient = PracticeSession::make (std::nullopt, Date { -1.0e300 }, 1);
    {
        LibraryStore store (file);
        store.record (session);
        store.record (ancient);
        store.record (session); // INSERT OR REPLACE: still one row
    }
    gc::test::RawDatabase raw (file);
    CHECK (raw.rows ("SELECT id, song_id, typeof(start), typeof(seconds) FROM practice_sessions ORDER BY start")
           == std::vector<std::vector<std::string>> { { ancient.id.upperString(), "NULL", "real", "real" },
                                                      { session.id.upperString(), songID.upperString(), "real", "real" } });
    CHECK (raw.real ("SELECT start FROM practice_sessions WHERE song_id IS NOT NULL") == 1000.5);
    CHECK (raw.real ("SELECT seconds FROM practice_sessions WHERE song_id IS NOT NULL") == 42.25);

    const LibraryStore store (file);
    CHECK (store.sessions() == std::vector<PracticeSession> { ancient, session });
}

TEST_CASE ("LibraryStore: session rows with an invalid id are skipped; lower-case ids are read", "[library][store][sessions]")
{
    gc::test::TempDir dir;
    const auto file = dir.child ("library.sqlite");
    {
        LibraryStore store (file);
    }
    {
        gc::test::RawDatabase raw (file);
        raw.exec ("INSERT INTO practice_sessions (id, song_id, start, seconds) VALUES "
                  "('not-a-uuid', NULL, 1, 2), "
                  "('aaaaaaaa-0000-4000-8000-000000000001', 'garbage', 3, 4), "
                  "('AAAAAAAA-0000-4000-8000-000000000002', 'bbbbbbbb-0000-4000-8000-000000000003', 5, 6)");
    }
    const LibraryStore store (file);
    const auto sessions = store.sessions();
    REQUIRE (sessions.size() == 2);
    CHECK (sessions[0].id == *Uuid::parse ("AAAAAAAA-0000-4000-8000-000000000001"));
    CHECK_FALSE (sessions[0].songID.has_value());
    CHECK (sessions[0].start == Date { 3 });
    CHECK (sessions[1].songID == Uuid::parse ("BBBBBBBB-0000-4000-8000-000000000003"));
    CHECK (sessions[1].seconds == 6);
}
