// Port of LibraryManagerTests.swift (the three leveled-vocals tests run here with a
// stand-in renderer; WP7 adds them with the real VocalLeveler), plus the path-escape
// cases of plan §2.1 / decision 8.
#include <catch2/catch_test_macros.hpp>

#include "domain/SampleSong.h"
#include "gc/domain/MixerState.h"
#include "gc/library/LibraryManager.h"
#include "library/LibraryTestSupport.h"

#include <memory>

using gc::AppPaths;
using gc::LibraryError;
using gc::LibraryManager;
using gc::LibraryStore;
using gc::Song;
using gc::StemKind;
using gc::Take;
using gc::Uuid;

namespace
{
/** The Swift `setUp`: a library under <tmp>/lib with one imported song (the managed
    copy is written directly; AudioImporter is WP4) and a vocals stem. */
struct Fixture
{
    gc::test::TempDir root;
    AppPaths paths { root.child ("lib") };
    juce::File original = root.child ("original.wav");
    std::unique_ptr<LibraryStore> store;
    std::unique_ptr<LibraryManager> manager;
    Song song = gc::test::sampleSong();

    Fixture()
    {
        paths.createDirectories();
        gc::test::writeTone (original);
        store = std::make_unique<LibraryStore> (paths.database());
        const auto directory = paths.songDirectory (song.id);
        directory.createDirectory();
        original.copyFileTo (directory.getChildFile (song.sourceFileName));
        song.originalPath = original.getFullPathName().toStdString();
        gc::test::writeTone (directory.getChildFile ("stems/job/vocals.wav"));
        song.stems = { { StemKind::vocals, "stems/job/vocals.wav" } };
        song.mixer = gc::MixerState ({ StemKind::vocals });
        store->upsert (song);
        manager = std::make_unique<LibraryManager> (*store, paths);
    }

    juce::File songDirectory() const { return paths.songDirectory (song.id); }
};

Take take (const Uuid& id, std::string name, std::string fileName)
{
    Take result;
    result.id = id;
    result.name = std::move (name);
    result.fileName = std::move (fileName);
    result.date = gc::Date::now();
    result.end = 1;
    return result;
}

/** Stand-in for VocalLeveler::render: copies the stem and counts calls. */
struct CopyRenderer
{
    std::shared_ptr<int> calls = std::make_shared<int> (0);
    void operator() (const juce::File& vocals, const juce::File& destination) const
    {
        ++*calls;
        CHECK (destination.getFileName() == ".vocals.leveled.partial.wav");
        if (! vocals.copyFileTo (destination))
            throw std::runtime_error ("copy failed");
    }
};
} // namespace

TEST_CASE ("LibraryManager: deleting a song removes managed files but never the original", "[library][manager]")
{
    Fixture f;
    f.manager->deleteSong (f.song);
    CHECK (f.store->allSongs().empty());
    CHECK_FALSE (f.songDirectory().exists());
    CHECK (f.original.existsAsFile());
}

TEST_CASE ("LibraryManager: deleting a song without a directory only removes the row", "[library][manager]")
{
    Fixture f;
    f.songDirectory().deleteRecursively();
    f.manager->deleteSong (f.song);
    CHECK (f.store->allSongs().empty());
}

TEST_CASE ("LibraryManager: deleting stems keeps the song", "[library][manager]")
{
    Fixture f;
    const auto updated = f.manager->deleteStems (f.song);
    CHECK (updated.stems.empty());
    CHECK_FALSE (updated.mixer.has_value());
    CHECK_FALSE (updated.separation.has_value());
    CHECK (f.store->allSongs() == std::vector<Song> { updated });
    CHECK_FALSE (f.songDirectory().getChildFile ("stems").exists());
    CHECK (f.songDirectory().getChildFile (f.song.sourceFileName).existsAsFile());
}

TEST_CASE ("LibraryManager: resolves stem files inside the song directory", "[library][manager]")
{
    Fixture f;
    CHECK (f.manager->stemFiles (f.song)
           == std::map<StemKind, juce::File> { { StemKind::vocals, f.songDirectory().getChildFile ("stems/job/vocals.wav") } });
    CHECK (f.manager->sourceFile (f.song) == f.songDirectory().getChildFile ("source.wav"));
    CHECK_FALSE (f.manager->artworkFile (f.song).has_value());
}

TEST_CASE ("LibraryManager: refuses stem paths that escape the song directory", "[library][manager]")
{
    Fixture f;
    auto tampered = f.song;
    tampered.stems = { { StemKind::vocals, "../../../etc/passwd" } };
    CHECK (f.manager->stemFiles (tampered).empty());
}

TEST_CASE ("LibraryManager: path escape cases", "[library][manager][escape]")
{
    Fixture f;
    const auto directory = f.songDirectory();
    const auto rejected = { "../x.wav", "..", "stems/../../x.wav", "stems/job/../../../x.wav", "/etc/passwd",
                            "\\Windows\\win.ini", "..\\..\\x.wav", "stems\\job\\vocals.wav", "C:\\x.wav", "C:/x.wav",
                            "C:x.wav", "\\\\server\\share\\x.wav", "//server/share/x.wav", "", ".", "./", "stems/..",
                            "stems/job/vocals.wav:stream" };
    for (const auto* path : rejected)
    {
        INFO (path);
        CHECK_FALSE (f.manager->resolve (path, f.song).has_value());
    }
    // Paths that stay inside are normalised, like Swift's standardizedFileURL.
    CHECK (f.manager->resolve ("stems/../source.wav", f.song) == directory.getChildFile ("source.wav"));
    CHECK (f.manager->resolve ("./stems/./job//vocals.wav", f.song) == directory.getChildFile ("stems/job/vocals.wav"));
    CHECK (f.manager->resolve ("takes/new.wav", f.song) == directory.getChildFile ("takes/new.wav")); // need not exist
}

TEST_CASE ("LibraryManager: refuses symbolic links that leave the song directory", "[library][manager][escape]")
{
    Fixture f;
    const auto directory = f.songDirectory();
    const auto outside = f.root.child ("outside");
    outside.createDirectory();
    gc::test::writeTone (outside.getChildFile ("vocals.wav"));
    if (! outside.createSymbolicLink (directory.getChildFile ("linked"), true)
        || ! f.original.createSymbolicLink (directory.getChildFile ("evil.wav"), true))
        SKIP ("symbolic links cannot be created here (Windows without developer mode)");
    // An inside link to an inside target is fine.
    REQUIRE (directory.getChildFile ("source.wav").createSymbolicLink (directory.getChildFile ("alias.wav"), true));

    CHECK_FALSE (f.manager->resolve ("linked/vocals.wav", f.song).has_value());
    CHECK_FALSE (f.manager->resolve ("evil.wav", f.song).has_value());
    CHECK (f.manager->resolve ("alias.wav", f.song) == directory.getChildFile ("alias.wav"));

    auto tampered = f.song;
    const auto evil = take (Uuid::random(), "x", "evil.wav");
    tampered.takes = { evil };
    CHECK (f.manager->takeFiles (tampered).empty());
    f.manager->deleteTake (evil, tampered);
    CHECK (f.original.existsAsFile());
}

TEST_CASE ("LibraryManager: stores takes inside the song directory", "[library][manager]")
{
    Fixture f;
    const auto id = Uuid::random();
    const auto file = f.manager->newTakeFile (f.song, id);
    CHECK (file == f.songDirectory().getChildFile ("takes/" + juce::String (id.upperString()) + ".wav"));
    CHECK (file.getParentDirectory().isDirectory());
    gc::test::writeTone (file);
    auto updated = f.song;
    const auto t = take (id, "Take 1", LibraryManager::relativeTakePath (id));
    CHECK (t.fileName == "takes/" + id.upperString() + ".wav");
    updated.takes = { t };
    f.store->upsert (updated);
    CHECK (f.manager->takeFiles (updated) == std::map<Uuid, juce::File> { { id, file } });

    const auto after = f.manager->deleteTake (t, updated);
    CHECK (after.takes.empty());
    REQUIRE (f.store->allSongs().size() == 1);
    CHECK (f.store->allSongs()[0].takes.empty());
    CHECK_FALSE (file.exists());
}

TEST_CASE ("LibraryManager: take files that do not exist are not listed", "[library][manager]")
{
    Fixture f;
    auto song = f.song;
    song.takes = { take (Uuid::random(), "Gone", "takes/gone.wav") };
    CHECK (f.manager->takeFiles (song).empty());
}

TEST_CASE ("LibraryManager: refuses take paths that escape the song directory", "[library][manager]")
{
    Fixture f;
    auto tampered = f.song;
    const auto t = take (Uuid::random(), "x", "../../original.wav");
    tampered.takes = { t };
    CHECK (f.manager->takeFiles (tampered).empty());
    f.manager->deleteTake (t, tampered);
    CHECK (f.original.existsAsFile());
}

TEST_CASE ("LibraryManager: setting artwork stores it in the song folder", "[library][manager]")
{
    Fixture f;
    const juce::MemoryBlock jpeg ("\xFF\xD8\xFF\xE0", 4);
    const auto updated = f.manager->setArtwork (jpeg, f.song);
    CHECK (updated.artworkFileName == std::optional<std::string> ("artwork.jpg"));
    CHECK (f.store->allSongs() == std::vector<Song> { updated });
    const auto file = f.manager->artworkFile (updated);
    REQUIRE (file.has_value());
    CHECK (file->getParentDirectory() == f.songDirectory());
    juce::MemoryBlock written;
    REQUIRE (file->loadFileAsData (written));
    CHECK (written == jpeg);
}

TEST_CASE ("LibraryManager: setting artwork replaces the previous file", "[library][manager]")
{
    Fixture f;
    auto withPNG = f.song;
    withPNG.artworkFileName = "artwork.png";
    REQUIRE (f.songDirectory().getChildFile ("artwork.png").replaceWithData ("\x01", 1));
    const auto updated = f.manager->setArtwork (juce::MemoryBlock ("\xFF\xD8", 2), withPNG);
    CHECK (updated.artworkFileName == std::optional<std::string> ("artwork.jpg"));
    CHECK_FALSE (f.songDirectory().getChildFile ("artwork.png").exists());
}

TEST_CASE ("LibraryManager: setting artwork never removes a previous file outside the song", "[library][manager]")
{
    Fixture f;
    auto tampered = f.song;
    tampered.artworkFileName = "../../original.wav";
    f.manager->setArtwork (juce::MemoryBlock ("\xFF\xD8", 2), tampered);
    CHECK (f.original.existsAsFile());
}

TEST_CASE ("LibraryManager: leveled vocals are rendered once next to the vocals stem", "[library][manager][leveled]")
{
    Fixture f;
    const auto vocals = f.manager->stemFiles (f.song).at (StemKind::vocals);
    juce::MemoryBlock original;
    REQUIRE (vocals.loadFileAsData (original));
    CopyRenderer render;
    const auto file = f.manager->leveledVocals (f.song, render);
    CHECK (file.getParentDirectory() == vocals.getParentDirectory());
    CHECK (file.getFileName() == "vocals.leveled.wav");
    CHECK (file.existsAsFile());
    CHECK_FALSE (vocals.getSiblingFile (".vocals.leveled.partial.wav").exists());
    juce::MemoryBlock after;
    REQUIRE (vocals.loadFileAsData (after));
    CHECK (after == original);
    CHECK (f.manager->leveledVocals (f.song, render) == file); // cached: not rendered again
    CHECK (*render.calls == 1);
}

TEST_CASE ("LibraryManager: a failed render leaves no leveled vocals", "[library][manager][leveled]")
{
    Fixture f;
    const auto vocals = f.manager->stemFiles (f.song).at (StemKind::vocals);
    vocals.getSiblingFile (".vocals.leveled.partial.wav").replaceWithText ("stale");
    const LibraryManager::VocalRenderer failing = [] (const juce::File&, const juce::File& destination)
    {
        CHECK_FALSE (destination.exists()); // a stale partial file is removed first
        destination.replaceWithText ("half");
        throw std::runtime_error ("render failed");
    };
    CHECK_THROWS_AS (f.manager->leveledVocals (f.song, failing), std::runtime_error);
    CHECK_FALSE (vocals.getSiblingFile ("vocals.leveled.wav").exists());
}

TEST_CASE ("LibraryManager: leveled vocals need a vocals stem", "[library][manager][leveled]")
{
    Fixture f;
    auto noVocals = f.song;
    noVocals.stems.clear();
    try
    {
        f.manager->leveledVocals (noVocals, CopyRenderer {});
        FAIL ("expected an error");
    }
    catch (const LibraryError& error)
    {
        CHECK (error.kind() == LibraryError::Kind::noVocals);
    }
}

TEST_CASE ("LibraryManager: deleting stems also removes leveled vocals", "[library][manager][leveled]")
{
    Fixture f;
    const auto file = f.manager->leveledVocals (f.song, CopyRenderer {});
    f.manager->deleteStems (f.song);
    CHECK_FALSE (file.exists());
}

// PracticeExperienceTests.takeBackupIsIndependentAndNeverOverwrites
TEST_CASE ("LibraryManager: take backup is independent and never overwrites", "[library][manager][backup]")
{
    gc::test::TempDir dir;
    const auto root = dir.file();
    const AppPaths paths (root);
    paths.createDirectories();
    LibraryStore store (paths.database());
    LibraryManager library (store, paths);
    auto song = gc::test::sampleSong ("../Demo");
    for (int i = 0; i < 2; ++i)
    {
        const auto id = Uuid::random();
        gc::test::writeTone (library.newTakeFile (song, id));
        song.takes.push_back (take (id, "Chorus / 1", LibraryManager::relativeTakePath (id)));
    }
    library.store().upsert (song);
    CHECK_THROWS_AS (library.backupTakes (song, paths.songDirectory (song.id)), LibraryError);
    CHECK_THROWS_AS (library.backupTakes (song, paths.songs()), LibraryError);
    const auto first = library.backupTakes (song, root);
    const auto second = library.backupTakes (song, root);
    CHECK (first != second);
    CHECK (first.getParentDirectory() == root);
    CHECK (first.getFileName().startsWith ("Takes - ..-Demo - "));
    CHECK (first.getFileName().length() == juce::String ("Takes - ..-Demo - ").length() + 8);
    auto stale = song;
    stale.takes.pop_back();
    CHECK_THROWS_AS (library.deleteSong (stale), LibraryError);
    library.newTakeFile (song, song.takes[0].id).deleteFile();
    CHECK_THROWS_AS (library.backupTakes (song, root), LibraryError);
    CHECK (library.store().allSongs() == std::vector<Song> { song });
    library.deleteSong (song);
    const auto files = first.findChildFiles (juce::File::findFiles, false);
    CHECK (first.findChildFiles (juce::File::findFiles, false, "*.wav").size() == 2);
    CHECK (first.getChildFile ("1 - Chorus - 1.wav").existsAsFile());
    CHECK (first.getChildFile ("2 - Chorus - 1.wav").existsAsFile());
    for (const auto& file : files)
        CHECK (file.getSize() > 0);
}

TEST_CASE ("LibraryManager: take backup needs takes and refuses a folder inside Songs", "[library][manager][backup]")
{
    Fixture f;
    const auto outside = f.root.file();
    CHECK_THROWS_AS (f.manager->backupTakes (f.song, outside), LibraryError); // no takes
    auto song = f.song;
    const auto id = Uuid::random();
    gc::test::writeTone (f.manager->newTakeFile (song, id));
    song.takes = { take (id, "T", LibraryManager::relativeTakePath (id)) };
    CHECK_THROWS_AS (f.manager->backupTakes (song, f.paths.songs().getChildFile ("elsewhere")), LibraryError);
    // A link that points into Songs is resolved before the check.
    if (f.paths.songs().createSymbolicLink (f.root.child ("songs-link"), true))
        CHECK_THROWS_AS (f.manager->backupTakes (song, f.root.child ("songs-link")), LibraryError);
    // A take path that is a directory is not a take file.
    auto withFolder = song;
    withFolder.takes.push_back (take (Uuid::random(), "Folder", "stems"));
    f.songDirectory().getChildFile ("stems").createDirectory();
    CHECK_THROWS_AS (f.manager->backupTakes (withFolder, outside), LibraryError);
    CHECK (f.manager->backupTakes (song, outside).getChildFile ("1 - T.wav").existsAsFile());
}

TEST_CASE ("LibraryManager: backup names are safe and at most 48 characters", "[library][manager][backup]")
{
    Fixture f;
    auto song = f.song;
    song.title = std::string (60, 'x') + "/tail";
    const auto id = Uuid::random();
    gc::test::writeTone (f.manager->newTakeFile (song, id));
    song.takes = { take (id, "a:b\x01" "c\\d", LibraryManager::relativeTakePath (id)) };
    const auto folder = f.manager->backupTakes (song, f.root.file());
    CHECK (folder.getFileName().startsWith ("Takes - " + juce::String (std::string (48, 'x')) + " - "));
    CHECK (folder.getChildFile ("1 - a-b-c-d.wav").existsAsFile());
}
