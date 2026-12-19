// AppController (port of AppModel.swift): library, worker, separation,
// playback and practice flows, with the fake worker and a manual executor.
// The Swift app checks these flows only through DebugAutomation; the
// assertions mirror its checks.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "AppControllerTestSupport.h"

using namespace gc;
using namespace gc::test;
using Catch::Matchers::WithinAbs;

namespace
{
struct RecordingStudio final : app::StudioHooks
{
    std::vector<std::string> calls;
    bool recording = false, processing = false;

    void stopRecording() override { calls.push_back ("stopRecording"); }
    void finishSession() override { calls.push_back ("finishSession"); }
    void playbackStarted (const Uuid&) override { calls.push_back ("playbackStarted"); }
    void playbackStopped() override { calls.push_back ("playbackStopped"); }
    void refreshStats() override { calls.push_back ("refreshStats"); }
    bool isRecording() const override { return recording; }
    bool isProcessingTake() const override { return processing; }

    bool called (const std::string& name) const { return std::find (calls.begin(), calls.end(), name) != calls.end(); }
};

struct CountingListener final : app::AppController::Listener
{
    int count = 0;
    void appControllerChanged() override { ++count; }
};

juce::File writeImportFile (const juce::File& directory, const char* name, double seconds = 2)
{
    const auto file = directory.getChildFile (name);
    writeSignal (file, seconds, stemSignal (StemKind::other));
    return file;
}
} // namespace

// MARK: - Worker

TEST_CASE ("AppController: connecting the worker lists the models and picks the first goal", "[app]")
{
    AppFixture f;
    const auto& status = f.app().workerStatus();
    CHECK (status.state == app::WorkerStatus::State::ready);
    CHECK (status.info.device == "cpu");
    CHECK (f.app().models().size() == 3);
    REQUIRE (f.app().practiceGoal().has_value());
    CHECK (*f.app().practiceGoal() == PracticeGoal::playAlong);
    CHECK (f.app().mode() == SeparationMode::band6);
    CHECK (f.app().quality() == QualityTier::max);
    CHECK (f.factoryCalls == std::vector<worker::WorkerOptions> { worker::WorkerOptions {} });
}

TEST_CASE ("AppController: without a configured worker the status explains it", "[app]")
{
    AppFixture f ({}, false);
    CHECK (f.app().workerStatus().state == app::WorkerStatus::State::unavailable);
    CHECK (f.app().workerStatus().message == "The AI worker is not configured. See README → Worker setup.");
    CHECK (f.app().models().empty());
}

TEST_CASE ("AppController: a worker that fails to start is reported unavailable", "[app]")
{
    AppFixture f ([] (app::AppController::Options& options) { options.connectWorkerOnStart = false; });
    f.worker->helloError = worker::WorkerClientError::launchFailed ("no python");
    f.app().connectWorker();
    CHECK (f.app().workerStatus().state == app::WorkerStatus::State::connecting);
    f.executor.drain();
    CHECK (f.app().workerStatus().state == app::WorkerStatus::State::unavailable);
    CHECK (f.app().workerStatus().message == worker::WorkerClientError::launchFailed ("no python").what());
}

TEST_CASE ("AppController: goals and modes keep a deliverable quality", "[app]")
{
    AppFixture f;
    f.app().chooseGoal (PracticeGoal::backing);
    CHECK (f.app().mode() == SeparationMode::vocals);
    CHECK (f.app().quality() == QualityTier::max);
    CHECK (f.app().practiceGoal() == PracticeGoal::backing);

    f.app().setQuality (QualityTier::balanced);
    f.app().setMode (SeparationMode::band6);
    CHECK_FALSE (f.app().practiceGoal().has_value());
    CHECK (f.app().quality() == QualityTier::max);

    // A goal whose mode the catalog lacks is refused.
    f.app().chooseGoal (PracticeGoal::rhythm);
    CHECK (f.app().mode() == SeparationMode::band6);
    CHECK_FALSE (f.app().practiceGoal().has_value());
}

TEST_CASE ("AppController: the worker backend and device are saved and restart the worker", "[app]")
{
    TempDir settingsDir;
    persist::SettingsStore settings (settingsDir.child ("settings.json"));
    settings.set ("workerBackend", "torch");
    AppFixture f ([&] (app::AppController::Options& options) { options.settings = &settings; });
    CHECK (f.app().workerOptions() == worker::WorkerOptions { worker::WorkerBackend::torch, worker::WorkerDevice::automatic });
    REQUIRE (f.factoryCalls.size() == 1);
    CHECK (f.factoryCalls[0].backend == worker::WorkerBackend::torch);

    f.app().setWorkerOptions ({ worker::WorkerBackend::automatic, worker::WorkerDevice::cpu });
    f.executor.drain();

    CHECK (settings.getString ("workerBackend") == juce::String ("auto"));
    CHECK (settings.getString ("workerDevice") == juce::String ("cpu"));
    REQUIRE (f.factoryCalls.size() == 2);
    CHECK (f.factoryCalls[1] == worker::WorkerOptions { worker::WorkerBackend::automatic, worker::WorkerDevice::cpu });
    CHECK (f.worker->helloCalls == 2);
    CHECK (f.app().workerStatus().state == app::WorkerStatus::State::ready);
}

// MARK: - Library

TEST_CASE ("AppController: importing files selects the last one and reports the failures together", "[app]")
{
    AppFixture f;
    TempDir input;
    const auto first = writeImportFile (input.file(), "first.wav");
    const auto second = writeImportFile (input.file(), "second.wav");
    const auto broken = input.child ("broken.txt");
    REQUIRE (broken.replaceWithText ("not audio"));
    auto query = f.app().query();
    query.search = "nothing matches";
    f.app().setQuery (query);

    f.app().importFiles ({ first, broken, second });
    CHECK (f.app().importInProgress());
    f.executor.drain();

    CHECK_FALSE (f.app().importInProgress());
    REQUIRE (f.app().songs().size() == 2);
    REQUIRE (f.app().selectedSong().has_value());
    CHECK (f.app().selectedSong()->title == "second");
    CHECK_FALSE (f.app().query().isFiltered());
    REQUIRE (f.app().alert().has_value());
    CHECK (f.app().alert()->title == "Some files could not be imported");
    CHECK (f.app().alert()->message.starts_with ("broken.txt: "));
    CHECK (first.existsAsFile());
}

TEST_CASE ("AppController: editing info trims and saves, an empty title is refused", "[app]")
{
    AppFixture f;
    const auto song = f.addSong();
    f.app().updateInfo (song, "  New Title ", " Band ", "Album");
    CHECK (f.stored (song.id).title == "New Title");
    CHECK (f.stored (song.id).artist == "Band");
    CHECK (f.app().song (song.id)->album == "Album");

    f.app().updateInfo (song, "   ", "x", "y");
    REQUIRE (f.app().alert().has_value());
    CHECK (f.app().alert()->message == "A song needs a title.");
    CHECK (f.stored (song.id).title == "New Title");
}

TEST_CASE ("AppController: favourite toggles and is saved; listeners hear about it", "[app]")
{
    AppFixture f;
    CountingListener listener;
    f.app().addListener (&listener);
    const auto song = f.addSong();
    f.app().toggleFavorite (song);
    CHECK (f.stored (song.id).isFavorite);
    CHECK (listener.count > 0);
    f.app().removeListener (&listener);
}

TEST_CASE ("AppController: deleting a song removes it and unloads it", "[app]")
{
    AppFixture f;
    const auto song = f.addSeparatedSong();
    f.app().selectSong (song.id);
    f.app().loadPlayer (song);
    REQUIRE (f.app().loadedSongID() == song.id);

    f.app().deleteSong (song);

    CHECK (f.app().songs().empty());
    CHECK_FALSE (f.app().loadedSongID().has_value());
    CHECK_FALSE (f.app().selectedSongID().has_value());
    CHECK_FALSE (f.paths.songDirectory (song.id).exists());
    CHECK_FALSE (f.engine.isLoaded());
}

TEST_CASE ("AppController: a stale song (its takes changed) is kept", "[app]")
{
    AppFixture f;
    auto song = f.addSong();
    auto withTake = song;
    Take take;
    take.id = Uuid::random();
    take.name = "Take 1";
    take.fileName = "takes/" + take.id.upperString() + ".wav";
    withTake.takes.push_back (take);
    f.app().save (withTake);

    f.app().deleteSong (song);

    REQUIRE (f.app().alert().has_value());
    CHECK (f.app().alert()->title == "Song kept in library");
    CHECK (f.app().alert()->message == "Check your recordings and try again.");
    CHECK (f.app().songs().size() == 1);
}

TEST_CASE ("AppController: song files cannot change while separating, recording or saving a take", "[app]")
{
    AppFixture f;
    RecordingStudio studio;
    f.app().setStudio (&studio);
    const auto song = f.addSong();
    CHECK (f.app().canChangeSongFiles (song));
    studio.recording = true;
    CHECK_FALSE (f.app().canChangeSongFiles (song));
    studio.recording = false;
    studio.processing = true;
    CHECK_FALSE (f.app().canChangeSongFiles (song));
    studio.processing = false;

    f.worker->catalog[1].id = "hold-vocals";
    f.app().connectWorker();
    f.executor.drain();
    f.app().chooseGoal (PracticeGoal::backing);
    f.app().startSeparation (song);
    REQUIRE (f.app().job().has_value());
    CHECK_FALSE (f.app().canChangeSongFiles (song));
    f.app().deleteSong (song);
    CHECK (f.app().songs().size() == 1);
    f.app().setStudio (nullptr);
    f.app().cancelSeparation();
    f.executor.drain();
}

TEST_CASE ("AppController: backup and delete copies the takes, removes the song and reveals the folder", "[app]")
{
    AppFixture f;
    auto song = f.addSong ("Backed Up");
    Take take;
    take.id = Uuid::random();
    take.name = "Riff";
    take.fileName = "takes/" + take.id.upperString() + ".wav";
    writeSignal (f.paths.songDirectory (song.id).getChildFile (take.fileName), 1, stemSignal (StemKind::guitar));
    song.takes.push_back (take);
    f.app().save (song);
    std::vector<juce::File> revealed;
    f.app().onReveal = [&] (const juce::File& file) { revealed.push_back (file); };
    TempDir destination;

    f.app().backupAndDelete (song, destination.file());
    CHECK (f.app().backingUpSongID() == song.id);
    CHECK_FALSE (f.app().canChangeSongFiles (song));
    f.executor.drain();

    CHECK_FALSE (f.app().backingUpSongID().has_value());
    CHECK (f.app().songs().empty());
    REQUIRE (revealed.size() == 1);
    CHECK (revealed[0].getParentDirectory() == destination.file());
    CHECK (revealed[0].getNumberOfChildFiles (juce::File::findFiles) == 1);
}

TEST_CASE ("AppController: a failed backup keeps the song", "[app]")
{
    AppFixture f;
    const auto song = f.addSong();
    f.app().backupAndDelete (song, f.paths.songs()); // inside the library, and no takes
    f.executor.drain();
    REQUIRE (f.app().alert().has_value());
    CHECK (f.app().alert()->title == "Song kept in library");
    CHECK (f.app().songs().size() == 1);
}

TEST_CASE ("AppController: deleting stems unloads the song and clears its separation", "[app]")
{
    AppFixture f;
    const auto song = f.addSeparatedSong();
    f.app().loadPlayer (song);
    f.app().deleteStems (song);
    CHECK_FALSE (f.app().loadedSongID().has_value());
    CHECK_FALSE (f.stored (song.id).hasStems());
    CHECK_FALSE (f.paths.songDirectory (song.id).getChildFile ("stems").exists());
}

TEST_CASE ("AppController: the sidebar selection maps onto the query", "[app]")
{
    AppFixture f;
    RecordingStudio studio;
    f.app().setStudio (&studio);
    f.app().setSidebarSelection (app::SidebarItem::forArtist ("Band"));
    CHECK (f.app().query().artist == std::optional<std::string> ("Band"));
    CHECK (f.app().sidebarSelection() == app::SidebarItem::forArtist ("Band"));
    f.app().setSidebarSelection (app::SidebarItem::statistics());
    CHECK (f.app().showStatistics());
    CHECK (studio.called ("refreshStats"));
    CHECK (f.app().sidebarSelection() == app::SidebarItem::statistics());
    f.app().setSidebarSelection (app::SidebarItem::forSection (LibrarySection::favorites));
    CHECK_FALSE (f.app().showStatistics());
    CHECK (f.app().query().section == LibrarySection::favorites);
    CHECK_FALSE (f.app().query().artist.has_value());
    f.app().setStudio (nullptr);
}

// MARK: - Separation

TEST_CASE ("AppController: a separation reports progress, saves the stems and loads the selected song", "[app]")
{
    AppFixture f;
    const auto song = f.addSong();
    f.app().selectSong (song.id);
    f.app().chooseGoal (PracticeGoal::backing);

    f.app().startSeparation (song);
    REQUIRE (f.app().job().has_value());
    CHECK (f.app().job()->songID == song.id);
    CHECK (f.app().job()->modelName == "Model vocals-max");
    const auto listsBefore = f.worker->listCalls;

    REQUIRE (f.executor.runOneBackground());
    f.executor.runOneMain(); // loading model
    CHECK (f.app().job()->stage == worker::SeparationStage::loadingModel);
    CHECK_FALSE (f.app().job()->fraction.has_value());
    f.executor.runOneMain(); // progress
    CHECK (f.app().job()->fraction == 0.5);
    f.executor.drain();

    CHECK_FALSE (f.app().job().has_value());
    CHECK (f.worker->listCalls == listsBefore + 1);
    const auto stored = f.stored (song.id);
    CHECK (stored.hasStems());
    REQUIRE (stored.mixer.has_value());
    CHECK ((*stored.mixer)[StemKind::vocals].isMuted); // the backing goal's preset
    CHECK (stored.mixer->stabilizeBacking);
    CHECK (f.app().loadedSongID() == song.id);
    CHECK (f.engine.isLoaded());
    CHECK_FALSE (f.app().alert().has_value());
}

TEST_CASE ("AppController: a failed separation alerts and offers the log", "[app]")
{
    AppFixture f;
    f.worker->catalog[1].id = "fail-vocals";
    f.app().connectWorker();
    f.executor.drain();
    const auto song = f.addSong();
    f.app().chooseGoal (PracticeGoal::backing);

    f.app().startSeparation (song);
    f.executor.drain();

    CHECK_FALSE (f.app().job().has_value());
    REQUIRE (f.app().alert().has_value());
    CHECK (f.app().alert()->title == "Separation failed");
    CHECK (f.app().alert()->offerLog);
    CHECK (f.app().alert()->message == worker::WorkerClientError::worker ("separation_failed", "boom").what());
    CHECK_FALSE (f.stored (song.id).hasStems());
}

TEST_CASE ("AppController: a cancelled re-separation restores the playback bookmark", "[app]")
{
    AppFixture f;
    f.worker->catalog[1].id = "hold-vocals";
    f.app().connectWorker();
    f.executor.drain();
    const auto song = f.addSeparatedSong();
    f.app().selectSong (song.id);
    f.app().loadPlayer (song);
    f.app().setLoop (LoopRegion::make (1, 3));
    f.app().seek (2);
    f.app().togglePlayback();
    f.app().updateMixer ([] (MixerState& m) { m[StemKind::vocals].volume = 0.5f; });
    f.app().setRate (0.75f);
    f.app().chooseGoal (PracticeGoal::backing);

    f.app().startSeparation (song);
    // The unsaved mix and practice settings are saved before unloading.
    CHECK ((*f.stored (song.id).mixer)[StemKind::vocals].volume == 0.5f);
    CHECK (f.stored (song.id).practice.rate == 0.75f);
    CHECK_FALSE (f.app().loadedSongID().has_value());
    CHECK_FALSE (f.app().canChangeSongFiles (song));
    f.executor.runOneBackground(); // the job waits in the worker…
    f.app().cancelSeparation();     // …until it is cancelled
    f.executor.drain();
    f.executor.advance (1000);

    CHECK_FALSE (f.app().job().has_value());
    CHECK_FALSE (f.app().alert().has_value());
    CHECK (f.worker->cancelled.size() == 1);
    CHECK (f.app().loadedSongID() == song.id);
    CHECK (f.app().loop() == LoopRegion::make (1, 3));
    CHECK_THAT (f.app().currentTime(), WithinAbs (2, 1e-3));
    CHECK (f.app().isPlaying());
    CHECK (f.stored (song.id).stems == song.stems);
}

TEST_CASE ("AppController: a separation of another song does not restore playback", "[app]")
{
    AppFixture f;
    f.worker->catalog[1].id = "fail-vocals";
    f.app().connectWorker();
    f.executor.drain();
    const auto separated = f.addSeparatedSong();
    const auto other = f.addSong ("Other");
    f.app().selectSong (other.id);
    f.app().chooseGoal (PracticeGoal::backing);

    f.app().startSeparation (separated);
    REQUIRE (f.app().job().has_value());
    f.executor.drain();

    CHECK (f.app().alert().has_value());
    CHECK_FALSE (f.app().loadedSongID().has_value());
}

// MARK: - Playback and practice

TEST_CASE ("AppController: loading applies the song's mixer and practice settings", "[app]")
{
    AppFixture f;
    RecordingStudio studio;
    f.app().setStudio (&studio);
    auto song = f.addSeparatedSong();
    MixerState mixer ({ StemKind::vocals, StemKind::instrumental });
    mixer[StemKind::instrumental].isMuted = true;
    song.mixer = mixer;
    song.practice.rate = 0.8f;
    song.practice.pitchSemitones = -2;
    f.app().save (song);

    f.app().loadPlayer (song);

    CHECK (f.app().loadedSongID() == song.id);
    CHECK (f.app().mixer() == mixer);
    CHECK (f.engine.mixer() == mixer);
    CHECK (f.engine.rate() == 0.8f);
    CHECK (f.engine.pitchSemitones() == -2.0f);
    CHECK (f.app().practice() == song.practice);
    CHECK_FALSE (f.app().isPlaying());
    CHECK (studio.called ("finishSession"));
    f.app().setStudio (nullptr);
}

TEST_CASE ("AppController: a song without stems is not loaded; a failing load alerts", "[app]")
{
    AppFixture f;
    const auto plain = f.addSong();
    f.app().loadPlayer (plain);
    CHECK_FALSE (f.app().loadedSongID().has_value());

    auto broken = f.addSeparatedSong();
    broken.stems[StemKind::drums] = "stems/missing/drums.wav";
    f.app().save (broken);
    auto mismatched = broken;
    writeSignal (f.paths.songDirectory (broken.id).getChildFile ("stems/missing/drums.wav"), 1, stemSignal (StemKind::drums));
    f.app().loadPlayer (mismatched);
    CHECK_FALSE (f.app().loadedSongID().has_value());
    REQUIRE (f.app().alert().has_value());
    CHECK (f.app().alert()->title == "Something went wrong");
}

TEST_CASE ("AppController: the waveform is computed in the background and cached", "[app]")
{
    AppFixture f;
    const auto song = f.addSeparatedSong();
    f.app().loadPlayer (song);
    CHECK (f.app().waveform().empty());
    f.executor.drain();
    CHECK (f.app().waveform().size() == 1600);

    const auto folder = song.stemsFolder().value();
    const auto cache = f.paths.songDirectory (song.id).getChildFile (
        juce::String ("waveform-") + juce::String (folder).replaceCharacter ('/', '-') + ".json");
    REQUIRE (cache.existsAsFile());

    REQUIRE (cache.replaceWithText ("[0.25,0.5]"));
    f.app().unloadPlayer();
    CHECK (f.app().waveform().empty());
    f.app().loadPlayer (song);
    f.executor.drain();
    CHECK (f.app().waveform() == std::vector<float> { 0.25f, 0.5f });
}

TEST_CASE ("AppController: speed and pitch apply at once and are saved 400 ms after the last change", "[app]")
{
    AppFixture f;
    const auto song = f.addSeparatedSong();
    f.app().loadPlayer (song);
    f.executor.drain();

    f.app().setRate (0.7f);
    f.executor.advance (300);
    f.app().setPitch (2.4f);
    CHECK (f.engine.rate() == 0.7f);
    CHECK (f.engine.pitchSemitones() == 2.0f);
    CHECK (f.app().practice().pitchSemitones == 2.0f);
    f.executor.advance (399);
    CHECK (f.stored (song.id).practice.rate == 1.0f);
    f.executor.advance (1);
    CHECK (f.stored (song.id).practice.rate == 0.7f);
    CHECK (f.stored (song.id).practice.pitchSemitones == 2.0f);

    f.app().setRate (9);
    CHECK (f.app().practice().rate == 1.5f); // clamped by the engine
}

TEST_CASE ("AppController: mixer changes apply at once and are saved after 400 ms", "[app]")
{
    AppFixture f;
    const auto song = f.addSeparatedSong();
    f.app().loadPlayer (song);
    f.executor.drain();

    f.app().applyPreset (PracticePreset::vocalsOnly);
    CHECK ((*f.app().mixer())[StemKind::instrumental].isMuted);
    CHECK (f.engine.mixer()[StemKind::instrumental].isMuted);
    CHECK_FALSE (f.stored (song.id).mixer.has_value());
    f.executor.advance (400);
    REQUIRE (f.stored (song.id).mixer.has_value());
    CHECK ((*f.stored (song.id).mixer)[StemKind::instrumental].isMuted);
}

TEST_CASE ("AppController: loops are marked at the playhead, clamped, saved, activated and edited", "[app]")
{
    AppFixture f;
    const auto song = f.addSeparatedSong();
    f.app().loadPlayer (song);

    f.app().seek (1);
    f.app().markLoopStart();
    CHECK (f.app().loop() == LoopRegion::make (1, 5));
    CHECK (f.engine.loop() == LoopRegion::make (1, 5));
    f.app().seek (4);
    f.app().markLoopEnd(); // A moves back to at most B − 4 s (Swift min)
    CHECK (f.app().loop() == LoopRegion::make (0, 4));
    f.app().setLoop (std::nullopt);
    f.app().seek (3);
    f.app().markLoopStart();
    CHECK (f.app().loop() == LoopRegion::make (3, 6)); // clamped to the song
    f.app().setLoop (std::nullopt);
    f.app().seek (2);
    f.app().markLoopEnd();
    CHECK (f.app().loop() == LoopRegion::make (0, 2));

    f.app().saveCurrentLoop();
    f.app().saveCurrentLoop();
    auto stored = f.stored (song.id);
    REQUIRE (stored.loops.size() == 2);
    CHECK (stored.loops[0].name == "Loop 1");
    CHECK (stored.loops[1].name == "Loop 2");

    f.app().setLoop (std::nullopt);
    f.app().activate (stored.loops[0]);
    CHECK (f.app().loop() == LoopRegion::make (0, 2));
    CHECK (f.app().isPlaying());

    f.app().rename (stored.loops[0], "  Chorus ", stored);
    f.app().rename (stored.loops[1], "   ", stored);
    stored = f.stored (song.id);
    CHECK (stored.loops[0].name == "Chorus");
    CHECK (stored.loops[1].name == "Loop 2");
    f.app().remove (stored.loops[1], stored);
    CHECK (f.stored (song.id).loops.size() == 1);
}

TEST_CASE ("AppController: play, pause and stop notify the studio and mark the song practised", "[app]")
{
    AppFixture f;
    RecordingStudio studio;
    f.app().setStudio (&studio);
    const auto song = f.addSeparatedSong();
    f.app().togglePlayback(); // nothing loaded: ignored
    CHECK_FALSE (f.app().isPlaying());
    f.app().loadPlayer (song);

    f.app().togglePlayback();
    CHECK (f.app().isPlaying());
    CHECK (f.engine.isPlaying());
    CHECK (studio.called ("playbackStarted"));
    CHECK (f.stored (song.id).lastPracticed.has_value());

    studio.calls.clear();
    f.app().togglePlayback();
    CHECK_FALSE (f.app().isPlaying());
    CHECK (studio.calls == std::vector<std::string> { "stopRecording", "playbackStopped" });

    f.app().togglePlayback();
    f.app().stopPlayback();
    CHECK_FALSE (f.app().isPlaying());
    CHECK_THAT (f.app().currentTime(), WithinAbs (0, 1e-9));
    f.app().setStudio (nullptr);
}

TEST_CASE ("AppController: the end of the song stops playback", "[app]")
{
    AppFixture f;
    RecordingStudio studio;
    f.app().setStudio (&studio);
    const auto song = f.addSeparatedSong ({ StemKind::vocals, StemKind::instrumental }, "Short", 1);
    f.app().loadPlayer (song);
    f.app().togglePlayback();
    f.engine.renderOffline (1.2);
    studio.calls.clear();

    f.app().dispatchNotifications();

    CHECK_FALSE (f.app().isPlaying());
    CHECK (studio.calls == std::vector<std::string> { "stopRecording", "playbackStopped" });
    f.app().setStudio (nullptr);
}

TEST_CASE ("AppController: takes get their levels and can be deleted", "[app]")
{
    AppFixture f;
    auto song = f.addSeparatedSong();
    Take take;
    take.id = Uuid::random();
    take.name = "Take 1";
    take.fileName = "takes/" + take.id.upperString() + ".wav";
    writeSignal (f.paths.songDirectory (song.id).getChildFile (take.fileName), 6, stemSignal (StemKind::guitar));
    song.takes.push_back (take);
    f.app().save (song);
    f.app().loadPlayer (song);

    f.app().updateTake (take, song, [] (Take& t) { t.isMuted = true; });
    CHECK (f.stored (song.id).takes[0].isMuted);

    f.app().deleteTake (take, f.stored (song.id));
    CHECK (f.stored (song.id).takes.empty());
    CHECK_FALSE (f.paths.songDirectory (song.id).getChildFile (take.fileName).exists());
    CHECK (f.app().song (song.id)->takes.empty());
}

TEST_CASE ("AppController: saved mixes are named, applied, renamed and removed", "[app]")
{
    AppFixture f;
    const auto song = f.addSeparatedSong();
    f.app().loadPlayer (song);
    f.app().updateMixer ([] (MixerState& m) { m[StemKind::vocals].volume = 0.4f; });
    f.app().saveCurrentMix();
    auto stored = f.stored (song.id);
    REQUIRE (stored.mixes.size() == 1);
    CHECK (stored.mixes[0].name == "Mix 1");

    f.app().updateMixer ([] (MixerState& m) { m[StemKind::vocals].volume = 1; });
    f.app().apply (stored.mixes[0]);
    CHECK ((*f.app().mixer())[StemKind::vocals].volume == 0.4f);

    f.app().rename (stored.mixes[0], " Quiet ", stored);
    CHECK (f.stored (song.id).mixes[0].name == "Quiet");
    f.app().remove (f.stored (song.id).mixes[0], f.stored (song.id));
    CHECK (f.stored (song.id).mixes.empty());
}

// MARK: - Transcription and lyrics

TEST_CASE ("AppController: transcription needs a worker and a vocals stem", "[app]")
{
    AppFixture f;
    const auto plain = f.addSong();
    std::exception_ptr error;
    f.app().transcribeVocals (plain, "en", [&] (std::optional<std::string>, std::exception_ptr e) { error = e; });
    f.executor.drain();
    REQUIRE (error != nullptr);
    try
    {
        std::rethrow_exception (error);
    }
    catch (const TranscriptionError& e)
    {
        CHECK (e.kind() == TranscriptionError::Kind::unavailable);
    }
}

TEST_CASE ("AppController: transcribed words become LRC lyrics", "[app]")
{
    AppFixture f;
    const auto song = f.addSeparatedSong();
    f.worker->words = { { "Hello", 1.0, 1.5 }, { "world", 1.6, 2.0 } };
    std::optional<std::string> lyrics;
    f.app().transcribeVocals (song, "en", [&] (std::optional<std::string> text, std::exception_ptr) { lyrics = text; });
    CHECK_FALSE (lyrics.has_value());
    f.executor.drain();
    REQUIRE (lyrics.has_value());
    CHECK (lyrics->find ("Hello world") != std::string::npos);
    REQUIRE (f.worker->transcriptions.size() == 1);
    CHECK (f.worker->transcriptions[0].first.getFileName() == "vocals.wav");
    CHECK (f.worker->transcriptions[0].second == "en");

    f.worker->transcribeError = worker::WorkerClientError::transcriptionUnavailable();
    std::exception_ptr error;
    f.app().transcribeVocals (song, "xx", [&] (std::optional<std::string>, std::exception_ptr e) { error = e; });
    f.executor.drain();
    REQUIRE (error != nullptr);
    CHECK_THROWS_AS (std::rethrow_exception (error), TranscriptionError);
}

TEST_CASE ("AppController: lyrics searches go through the shared LRCLIB client", "[app]")
{
    int requests = 0;
    AppFixture f ([&] (app::AppController::Options& options) {
        options.lyricsTransport = [&] (const LyricsRequest& request) {
            ++requests;
            CHECK (request.url.find ("track_name=Song") != std::string::npos);
            return LyricsResponse { 200, {}, R"([{"id":7,"trackName":"Song","artistName":"Band","duration":6,"plainLyrics":"la la","syncedLyrics":null,"instrumental":false}])" };
        };
    });
    std::vector<LyricsSearch::Match> matches;
    f.app().searchLyrics ("Song", "Band", 6, [&] (std::vector<LyricsSearch::Match> m, std::exception_ptr) { matches = m; });
    f.executor.drain();
    CHECK (requests == 1);
    REQUIRE (matches.size() == 1);
    CHECK (matches[0].id == 7);
}

TEST_CASE ("AppController: destroying the controller cancels running work", "[app]")
{
    AppFixture f;
    f.worker->catalog[1].id = "hold-vocals";
    f.app().connectWorker();
    f.executor.drain();
    const auto song = f.addSong();
    f.app().chooseGoal (PracticeGoal::backing);
    f.app().startSeparation (song);
    f.controller.reset(); // runs the job to its cancellation, posts nothing that runs
    f.executor.drainMain();
    CHECK (f.worker->cancelled.size() == 1);
}

TEST_CASE ("AppController: the audio output hears when a song is loaded and unloaded", "[app]")
{
    struct Output final : app::AudioOutput
    {
        std::vector<double> loaded;
        int unloaded = 0;
        void songLoaded (double sampleRate) override { loaded.push_back (sampleRate); }
        void songUnloaded() override { ++unloaded; }
    } output;
    AppFixture f;
    f.app().setAudioOutput (&output);
    const auto song = f.addSeparatedSong();
    f.app().loadPlayer (song);
    CHECK (output.loaded == std::vector<double> { 44100.0 });
    f.app().unloadPlayer();
    CHECK (output.unloaded == 1);
    f.app().setAudioOutput (nullptr);
}
