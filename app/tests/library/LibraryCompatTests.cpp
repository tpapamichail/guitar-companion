// The shared library format both ways (plan §4.1): golden/library.sqlite was written
// by the Swift LibraryStore (app/tools/swift-compat generate) and must read back in
// C++; golden/cpp/library.sqlite is written here and read by the Swift app
// (swift-compat verify). Both libraries hold the same content:
//   songs: golden song-full.json, song-legacy-minimal.json, and one row whose
//          document does not decode (skipped by both readers)
//   practice_sessions: two sessions (one with a song id, one without)
#include <catch2/catch_test_macros.hpp>

#include "gc/library/LibraryStore.h"
#include "gc/persist/SongCodec.h"
#include "library/LibraryTestSupport.h"
#include "persist/GoldenFiles.h"

using gc::Date;
using gc::LibraryStore;
using gc::PracticeSession;
using gc::Song;
using gc::Uuid;

namespace
{
using Rows = std::vector<std::vector<std::string>>;

std::vector<Song> expectedSongs()
{
    return { gc::persist::decodeSongDocument (gc::test::readGolden ("song-full.json")),
             gc::persist::decodeSongDocument (gc::test::readGolden ("song-legacy-minimal.json")) };
}

/** Kept in sync with `goldenSessions()` in app/tools/swift-compat. */
std::vector<PracticeSession> expectedSessions()
{
    PracticeSession withoutSong { *Uuid::parse ("DDDDDDDD-0000-4000-8000-000000000002"), std::nullopt, Date { 699999000.5 }, 12 };
    PracticeSession withSong { *Uuid::parse ("DDDDDDDD-0000-4000-8000-000000000001"),
                               Uuid::parse ("11111111-2222-4333-8444-555555555555"), Date { 700000500.25 }, 95.5 };
    return { withoutSong, withSong };
}

/** The undecodable row, inserted with raw SQL (kept in sync with swift-compat). */
const char* brokenRowSQL = "INSERT INTO songs (id, title, artist, date_imported, last_practiced, favorite, document) "
                           "VALUES ('DEADBEEF-0000-4000-8000-000000000000', 'Broken', '', 2000000000, NULL, 0, "
                           "CAST('{\"id\":\"broken\"}' AS BLOB));";

/** Copies a golden database to a temporary folder (opening it writes -wal/-shm files). */
juce::File copyOfGolden (const gc::test::TempDir& dir, const std::string& name)
{
    const juce::File golden (juce::String (gc::test::goldenPath (name).string()));
    REQUIRE (golden.existsAsFile());
    const auto copy = dir.child ("library.sqlite");
    REQUIRE (golden.copyFileTo (copy));
    return copy;
}

/** Everything both apps must store identically, except the JSON documents (whose key
    order may differ). */
Rows storedColumns (const juce::File& file)
{
    gc::test::RawDatabase raw (file);
    auto rows = raw.rows ("SELECT type, name, sql FROM sqlite_master ORDER BY rowid");
    for (auto& row : raw.rows ("SELECT id, title, artist, quote(date_imported), quote(last_practiced), favorite, "
                               "typeof(document) FROM songs ORDER BY id"))
        rows.push_back (row);
    for (auto& row : raw.rows ("SELECT id, quote(song_id), quote(start), quote(seconds) FROM practice_sessions ORDER BY id"))
        rows.push_back (row);
    rows.push_back (raw.rows ("PRAGMA journal_mode")[0]);
    return rows;
}

/** A library with the golden content, written by the C++ store. */
void writeCppLibrary (const juce::File& file)
{
    {
        LibraryStore store (file);
        for (const auto& song : expectedSongs())
            store.upsert (song);
        for (const auto& session : expectedSessions())
            store.record (session);
    }
    gc::test::RawDatabase (file).exec (brokenRowSQL);
}
} // namespace

TEST_CASE ("LibraryCompat: reads the library the Swift app wrote", "[library][compat][golden]")
{
    gc::test::TempDir dir;
    const auto file = copyOfGolden (dir, "library.sqlite");
    const LibraryStore store (file);
    CHECK (store.allSongs() == expectedSongs());
    CHECK (store.sessions() == expectedSessions());
    CHECK (store.sessions (Date { 700000000 }) == std::vector<PracticeSession> { expectedSessions()[1] });
}

TEST_CASE ("LibraryCompat: stores every column exactly like the Swift app", "[library][compat][golden]")
{
    gc::test::TempDir dir;
    const auto swift = copyOfGolden (dir, "library.sqlite");
    const auto cpp = dir.child ("cpp.sqlite");
    writeCppLibrary (cpp);
    CHECK (storedColumns (cpp) == storedColumns (swift));
}

TEST_CASE ("LibraryCompat: C++-written golden library is current", "[library][compat][golden]")
{
    gc::test::TempDir dir;
    const auto fresh = dir.child ("fresh.sqlite");
    writeCppLibrary (fresh);
    if (gc::test::updatingGolden())
    {
        const juce::File target (juce::String (gc::test::goldenPath ("cpp/library.sqlite").string()));
        target.deleteFile();
        REQUIRE (fresh.copyFileTo (target));
    }
    const auto committed = copyOfGolden (dir, "cpp/library.sqlite");
    CHECK (storedColumns (committed) == storedColumns (fresh));
    const LibraryStore store (committed);
    CHECK (store.allSongs() == expectedSongs());
    CHECK (store.sessions() == expectedSessions());
}
