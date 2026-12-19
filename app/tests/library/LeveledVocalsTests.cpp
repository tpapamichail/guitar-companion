// The three leveled-vocals tests of LibraryManagerTests.swift with the real
// VocalLeveler (WP2 ported them with a copying stand-in renderer).
#include <catch2/catch_test_macros.hpp>

#include "domain/SampleSong.h"
#include "export/ExportTestSupport.h"
#include "gc/domain/MixerState.h"
#include "gc/library/LeveledVocals.h"
#include "library/LibraryTestSupport.h"

#include <memory>

using gc::AppPaths;
using gc::LibraryError;
using gc::LibraryManager;
using gc::LibraryStore;
using gc::Song;
using gc::StemKind;

namespace
{
/** The Swift `setUp`: a library with one song and a vocals stem. */
struct Fixture
{
    gc::test::TempDir root;
    AppPaths paths { root.child ("lib") };
    std::unique_ptr<LibraryStore> store;
    std::unique_ptr<LibraryManager> manager;
    Song song = gc::test::sampleSong();

    Fixture()
    {
        paths.createDirectories();
        store = std::make_unique<LibraryStore> (paths.database());
        const auto directory = paths.songDirectory (song.id);
        directory.createDirectory();
        gc::test::writeTone (directory.getChildFile ("stems/job/vocals.wav"));
        song.stems = { { StemKind::vocals, "stems/job/vocals.wav" } };
        song.mixer = gc::MixerState ({ StemKind::vocals });
        store->upsert (song);
        manager = std::make_unique<LibraryManager> (*store, paths);
    }
};
} // namespace

TEST_CASE ("LeveledVocals: rendered once next to the vocals stem", "[library][leveled][audio]")
{
    Fixture f;
    const auto vocals = f.manager->stemFiles (f.song).at (StemKind::vocals);
    const auto original = gc::test::fileBytes (vocals);
    const auto file = gc::leveledVocals (*f.manager, f.song);
    CHECK (file.getParentDirectory() == vocals.getParentDirectory());
    CHECK (file.getFileName() == "vocals.leveled.wav");
    CHECK (gc::test::fileBytes (vocals) == original);
    const auto leveled = gc::test::readAll (file);
    CHECK (leveled.usesFloatingPointData);
    CHECK (leveled.buffer.getNumSamples() == 44100);
    CHECK (leveled.buffer.getNumChannels() == 2);
    CHECK (gc::test::audioPeak (leveled.buffer) <= 0.98f);
    CHECK_FALSE (vocals.getSiblingFile (".vocals.leveled.partial.wav").exists());

    const auto modified = file.getLastModificationTime();
    CHECK (gc::leveledVocals (*f.manager, f.song) == file); // cached: not rendered again
    CHECK (file.getLastModificationTime() == modified);
}

TEST_CASE ("LeveledVocals: need a vocals stem", "[library][leveled][audio]")
{
    Fixture f;
    auto noVocals = f.song;
    noVocals.stems.clear();
    try
    {
        gc::leveledVocals (*f.manager, noVocals);
        FAIL ("expected an error");
    }
    catch (const LibraryError& error)
    {
        CHECK (error.kind() == LibraryError::Kind::noVocals);
    }
}

TEST_CASE ("LeveledVocals: deleting stems also removes them", "[library][leveled][audio]")
{
    Fixture f;
    const auto file = gc::leveledVocals (*f.manager, f.song);
    REQUIRE (file.existsAsFile());
    f.manager->deleteStems (f.song);
    CHECK_FALSE (file.exists());
}

TEST_CASE ("LeveledVocals: an unreadable vocals stem leaves no leveled file", "[library][leveled][audio]")
{
    Fixture f;
    const auto vocals = f.manager->stemFiles (f.song).at (StemKind::vocals);
    vocals.replaceWithText ("not audio");
    CHECK_THROWS_AS (gc::leveledVocals (*f.manager, f.song), std::runtime_error);
    CHECK_FALSE (vocals.getSiblingFile ("vocals.leveled.wav").exists());
    CHECK_FALSE (vocals.getSiblingFile (".vocals.leveled.partial.wav").exists());
}
