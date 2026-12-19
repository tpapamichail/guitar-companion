// Port of SeparationServiceTests.swift, against the stub worker through the
// real WorkerClient (ClientConnection).
#include <catch2/catch_test_macros.hpp>

#include "../domain/SampleSong.h"
#include "../library/LibraryTestSupport.h"
#include "../process/TestPython.h"
#include "gc/worker/SeparationService.h"

#include <chrono>
#include <future>
#include <set>

using namespace gc;
using namespace gc::worker;

namespace
{
SeparationModel okModel()
{
    SeparationModel model;
    model.id = "ok";
    model.displayName = "OK";
    model.architecture = "Stub";
    model.mode = SeparationMode::vocals;
    model.stems = { StemKind::vocals, StemKind::instrumental };
    model.qualityTiers = { QualityTier::balanced };
    model.approxDownloadMB = 1;
    model.isInstalled = true;
    return model;
}

WorkerLaunch stubLaunch()
{
    const auto python = gc::test::python();
    if (! python)
        SKIP ("No Python 3 interpreter found (set GC_TEST_PYTHON)");
    std::vector<std::string> arguments { "-I" };
#if JUCE_WINDOWS
    arguments.insert (arguments.end(), { "-X", "utf8" });
#endif
    arguments.push_back (juce::File (GC_TEST_FIXTURES_DIR).getChildFile ("stub_worker.py").getFullPathName().toStdString());
    return WorkerLaunch { *python, std::move (arguments), std::nullopt, std::nullopt };
}

struct Fixture
{
    gc::test::TempDir root;
    AppPaths paths { root.file() };
    std::unique_ptr<LibraryStore> store;
    std::unique_ptr<ClientConnection> connection;
    std::unique_ptr<SeparationService> service;
    Song song = gc::test::sampleSong();

    Fixture()
    {
        paths.createDirectories();
        store = std::make_unique<LibraryStore> (paths.database());
        connection = std::make_unique<ClientConnection> (stubLaunch());
        service = std::make_unique<SeparationService> (*connection, *store, paths);
        gc::test::writeTone (paths.songDirectory (song.id).getChildFile ("source.wav"));
        song.sourceFileName = "source.wav";
        store->upsert (song);
    }

    juce::File songDirectory() const { return paths.songDirectory (song.id); }
};

template <typename Function>
std::optional<WorkerClientError> workerErrorOf (Function&& function)
{
    try
    {
        function();
    }
    catch (const WorkerClientError& error)
    {
        return error;
    }
    return std::nullopt;
}
} // namespace

TEST_CASE ("SeparationService: a successful separation updates the song and the library", "[worker][separation]")
{
    Fixture f;
    std::vector<SeparationUpdate> updates;
    const auto updated = f.service->separate (f.song, okModel(), QualityTier::balanced, PracticePreset::originalMix,
                                              [&] (const SeparationUpdate& update) { updates.push_back (update); });

    std::set<StemKind> kinds;
    for (const auto& [kind, path] : updated.stems)
        kinds.insert (kind);
    CHECK (kinds == std::set<StemKind> { StemKind::vocals, StemKind::instrumental });
    REQUIRE (updated.stems.contains (StemKind::vocals));
    const auto vocals = updated.stems.at (StemKind::vocals);
    CHECK (vocals.starts_with ("stems/"));
    CHECK (f.songDirectory().getChildFile (vocals).existsAsFile());
    REQUIRE (updated.separation.has_value());
    CHECK (updated.separation->modelID == "ok");
    CHECK (updated.separation->modelName == "OK");
    CHECK (updated.separation->quality == QualityTier::balanced);
    CHECK (updated.separation->elapsedSeconds == 0.5);
    REQUIRE (updated.mixer.has_value());
    CHECK (updated.mixer->stems() == std::vector<StemKind> { StemKind::vocals, StemKind::instrumental });
    CHECK (f.store->allSongs() == std::vector<Song> { updated });
    CHECK (! updates.empty());
    CHECK (std::holds_alternative<FinishedUpdate> (updates.back()));
}

TEST_CASE ("SeparationService: the initial mix is persisted and the latest song info survives", "[worker][separation]")
{
    Fixture f;
    auto edited = f.song;
    edited.title = "Renamed";
    f.store->upsert (edited);

    const auto updated = f.service->separate (f.song, okModel(), QualityTier::balanced, PracticePreset::withoutVocals);

    CHECK (updated.title == "Renamed");
    REQUIRE (updated.mixer.has_value());
    CHECK ((*updated.mixer)[StemKind::vocals].isMuted);
    CHECK (updated.mixer->stabilizeBacking);
    CHECK (f.store->allSongs() == std::vector<Song> { updated });
}

TEST_CASE ("SeparationService: reprocessing replaces the previous stems", "[worker][separation]")
{
    Fixture f;
    const auto first = f.service->separate (f.song, okModel(), QualityTier::balanced);
    const auto second = f.service->separate (first, okModel(), QualityTier::max);

    CHECK_FALSE (f.songDirectory().getChildFile (first.stems.at (StemKind::vocals)).exists());
    CHECK (f.songDirectory().getChildFile (second.stems.at (StemKind::vocals)).existsAsFile());
    CHECK (f.songDirectory().getChildFile ("stems").getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 1);
    CHECK (second.separation->quality == QualityTier::max);
}

TEST_CASE ("SeparationService: a failure leaves the song untouched", "[worker][separation]")
{
    Fixture f;
    auto failing = okModel();
    failing.id = "fail";

    const auto error = workerErrorOf ([&] { f.service->separate (f.song, failing, QualityTier::balanced); });

    REQUIRE (error.has_value());
    CHECK (*error == WorkerClientError::worker ("separation_failed", "boom"));
    CHECK (f.store->allSongs() == std::vector<Song> { f.song });
}

TEST_CASE ("SeparationService: cancelling cancels the worker job", "[worker][separation]")
{
    Fixture f;
    auto slow = okModel();
    slow.id = "slow";
    process::CancelToken cancel;
    std::promise<void> progressed;
    std::atomic<bool> signalled { false };

    auto task = std::async (std::launch::async, [&] {
        return workerErrorOf ([&] {
            f.service->separate (f.song, slow, QualityTier::balanced, PracticePreset::originalMix,
                                 [&] (const SeparationUpdate& update) {
                                     if (std::holds_alternative<ProgressUpdate> (update) && ! signalled.exchange (true))
                                         progressed.set_value();
                                 },
                                 cancel);
        });
    });
    REQUIRE (progressed.get_future().wait_for (std::chrono::seconds (20)) == std::future_status::ready);
    cancel.cancel();
    REQUIRE (task.wait_for (std::chrono::seconds (20)) == std::future_status::ready);

    const auto error = task.get();
    REQUIRE (error.has_value());
    CHECK (error->kind() == WorkerClientError::Kind::cancelled);
    CHECK (f.store->allSongs() == std::vector<Song> { f.song });
}

TEST_CASE ("SeparationService: a token cancelled before the start cancels at once", "[worker][separation]")
{
    Fixture f;
    auto slow = okModel();
    slow.id = "slow";
    process::CancelToken cancel;
    cancel.cancel();

    const auto error = workerErrorOf ([&] {
        f.service->separate (f.song, slow, QualityTier::balanced, PracticePreset::originalMix, {}, cancel);
    });

    REQUIRE (error.has_value());
    CHECK (error->kind() == WorkerClientError::Kind::cancelled);
    CHECK (f.store->allSongs() == std::vector<Song> { f.song });
}

TEST_CASE ("SeparationService: previous stems that point outside the song folder are never deleted", "[worker][separation]")
{
    Fixture f;
    const auto outside = f.root.child ("Outside");
    REQUIRE (outside.getChildFile ("keep.wav").create());
    auto escaping = f.song;
    escaping.stems[StemKind::vocals] = "stems/../../../Outside/keep.wav";
    f.store->upsert (escaping);

    f.service->separate (escaping, okModel(), QualityTier::balanced);

    CHECK (outside.getChildFile ("keep.wav").existsAsFile());
}
