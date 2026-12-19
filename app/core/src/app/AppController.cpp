// AppController: library, worker, separation and playback (port of AppModel.swift).
#include "gc/app/AppController.h"

#include "gc/domain/SongInfo.h"
#include "gc/persist/JsonNumbers.h"
#include "gc/process/ToolLocator.h"
#include "gc/support/Localization.h"
#include "gc/audio/Waveform.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace gc::app
{
namespace
{
    std::optional<std::vector<std::string>> toolArgv (const std::optional<juce::File>& tool)
    {
        if (! tool)
            return std::nullopt;
        return std::vector<std::string> { tool->getFullPathName().toStdString() };
    }

    std::string text (const juce::String& value) { return value.toStdString(); }

    std::vector<StemKind> stemKinds (const Song& song)
    {
        std::vector<StemKind> kinds;
        for (const auto& [kind, path] : song.stems)
            kinds.push_back (kind);
        return kinds;
    }

    /** `waveform-<stems folder with "/" → "-">.json` (plan §4.3). */
    std::string waveformCacheName (const Song& song)
    {
        std::vector<std::string> paths;
        for (const auto& [kind, path] : song.stems)
            paths.push_back (path);
        std::sort (paths.begin(), paths.end());
        std::string folder = "none";
        if (! paths.empty())
        {
            const auto slash = paths.front().find_last_of ('/');
            folder = slash == std::string::npos ? std::string {} : paths.front().substr (0, slash);
            std::replace (folder.begin(), folder.end(), '/', '-');
        }
        return "waveform-" + folder + ".json";
    }

    std::optional<std::vector<float>> readPeaks (const juce::File& cache)
    {
        if (! cache.existsAsFile())
            return std::nullopt;
        try
        {
            const auto json = nlohmann::json::parse (cache.loadFileAsString().toStdString());
            if (! json.is_array())
                return std::nullopt;
            std::vector<float> peaks;
            for (const auto& value : json)
            {
                if (! value.is_number())
                    return std::nullopt;
                peaks.push_back (value.get<float>());
            }
            return peaks;
        }
        catch (const std::exception&)
        {
            return std::nullopt;
        }
    }

    void writePeaks (const juce::File& cache, const std::vector<float>& peaks)
    {
        auto json = nlohmann::json::array();
        for (auto peak : peaks)
            json.push_back (persist::jsonNumber (peak));
        cache.replaceWithText (juce::String::fromUTF8 (json.dump().c_str()));
    }
} // namespace

void AppController::MainThread::operator() (std::function<void()> work) const
{
    executor->post ([guard = alive, task = std::move (work)] {
        if (! guard.expired())
            task();
    });
}

// MARK: - Construction

AppController::AppController (AppPaths paths, audio::PlaybackEngine& engine, Executor& workExecutor, Options controllerOptions)
    : appPaths (std::move (paths)), player (engine), executor (workExecutor), config (std::move (controllerOptions))
{
    appPaths.createDirectories();
    store = std::make_unique<LibraryStore> (appPaths.database());
    libraryManager = std::make_unique<LibraryManager> (*store, appPaths);
    importer = std::make_unique<AudioImporter> (appPaths, config.decoders);

    if (! config.ffmpeg)
        config.ffmpeg = [] { return toolArgv (process::ToolLocator::ffmpeg()); };
    if (! config.ytDlp)
        config.ytDlp = [] { return toolArgv (process::ToolLocator::ytDlp()); };
    if (! config.webDownloader)
        config.webDownloader = [] (const std::vector<std::string>& tool, const WebAddress& address, const juce::File& work,
                                   DownloadPermission permission, const process::CancelToken& cancel) {
            return URLDownloader (tool, work).download (address, permission, &cancel);
        };
    if (! config.lyricsTransport)
        config.lyricsTransport = LyricsSearch::httpTransport();
    if (! config.uptime)
        config.uptime = [] { return juce::Time::getMillisecondCounterHiRes() / 1000.0; };
    if (config.temporaryDirectory == juce::File())
        config.temporaryDirectory = juce::File::getSpecialLocation (juce::File::tempDirectory);
    lyricsSearch = std::make_shared<LyricsSearch> (config.lyricsTransport, config.appVersion);

    if (config.settings != nullptr)
    {
        if (const auto backend = config.settings->getString ("workerBackend"))
            options.backend = worker::parseWorkerBackend (backend->toStdString()).value_or (worker::WorkerBackend::automatic);
        if (const auto device = config.settings->getString ("workerDevice"))
            options.device = worker::parseWorkerDevice (device->toStdString()).value_or (worker::WorkerDevice::automatic);
    }

    player.onPlaybackFinished = [this] {
        studioHooks().stopRecording();
        studioHooks().playbackStopped();
        playing = false;
        changed();
    };

    reloadSongs();
    replaceWorker();
    if (config.connectWorkerOnStart)
        connectWorker();
}

AppController::~AppController()
{
    alive.reset();
    for (auto* token : { &jobToken, &backingToken, &webImportToken })
        if (*token)
            (*token)->cancel();
    executor.waitForBackgroundWork();
    player.onPlaybackFinished = nullptr;
}

void AppController::addListener (Listener* listener) { listeners.add (listener); }
void AppController::removeListener (Listener* listener) { listeners.remove (listener); }
void AppController::changed() { listeners.call ([] (Listener& l) { l.appControllerChanged(); }); }

void AppController::setStudio (StudioHooks* hooks)
{
    studio = hooks;
    changed();
}

StudioHooks& AppController::studioHooks() const { return studio != nullptr ? *studio : noStudio; }
void AppController::setAudioOutput (AudioOutput* output) { audioOutput = output; }

// MARK: - Library

std::vector<Song> AppController::visibleSongs() const { return libraryQuery.apply (librarySongs); }

void AppController::setQuery (LibraryQuery query)
{
    libraryQuery = std::move (query);
    changed();
}

void AppController::selectSong (std::optional<Uuid> id)
{
    selectedID = id;
    changed();
}

std::optional<Song> AppController::selectedSong() const { return selectedID ? song (*selectedID) : std::nullopt; }

std::optional<Song> AppController::song (const Uuid& id) const { return current (id); }

std::optional<Song> AppController::current (const Uuid& id) const
{
    const auto found = std::find_if (librarySongs.begin(), librarySongs.end(), [&] (const Song& s) { return s.id == id; });
    if (found == librarySongs.end())
        return std::nullopt;
    return *found;
}

SidebarItem AppController::sidebarSelection() const
{
    if (statisticsShown)
        return SidebarItem::statistics();
    if (libraryQuery.artist)
        return SidebarItem::forArtist (*libraryQuery.artist);
    return SidebarItem::forSection (libraryQuery.section);
}

void AppController::setSidebarSelection (const SidebarItem& item)
{
    switch (item.kind)
    {
        case SidebarItem::Kind::section:
            libraryQuery.section = item.section;
            libraryQuery.artist.reset();
            statisticsShown = false;
            break;
        case SidebarItem::Kind::artist:
            libraryQuery.section = LibrarySection::all;
            libraryQuery.artist = item.artist;
            statisticsShown = false;
            break;
        case SidebarItem::Kind::statistics:
            statisticsShown = true;
            studioHooks().refreshStats();
            break;
    }
    changed();
}

void AppController::setFocusMode (bool on)
{
    focus = on;
    changed();
}

void AppController::setPracticeDisplay (PracticeDisplay value)
{
    display = value;
    changed();
}

void AppController::setEditingLyrics (bool on)
{
    lyricsEditing = on;
    changed();
}

void AppController::setShowGuitarPanel (bool on)
{
    guitarPanelShown = on;
    changed();
}

void AppController::setEditingInfoID (std::optional<Uuid> id)
{
    editingInfo = id;
    changed();
}

void AppController::reloadSongs()
{
    try
    {
        librarySongs = store->allSongs();
    }
    catch (const std::exception& error)
    {
        showError (error);
    }
    changed();
}

void AppController::importFiles (const std::vector<juce::File>& files)
{
    importing = true;
    changed();
    executor.background ([this, files, main = mainThread(), songImporter = importer.get(), library = store.get()] {
        std::optional<Uuid> lastImported;
        std::vector<std::string> failures;
        for (const auto& file : files)
        {
            try
            {
                const auto song = songImporter->importFile (file);
                library->upsert (song);
                lastImported = song.id;
            }
            catch (const std::exception& error)
            {
                failures.push_back (file.getFileName().toStdString() + ": " + error.what());
            }
        }
        main ([this, lastImported, failures] {
            importing = false;
            reloadSongs();
            if (lastImported)
            {
                libraryQuery.clearFilters();
                selectedID = lastImported;
            }
            if (! failures.empty())
            {
                std::string message;
                for (const auto& failure : failures)
                    message += (message.empty() ? "" : "\n") + failure;
                showAlert ({ text (gc::tr ("Some files could not be imported")), message });
            }
            changed();
        });
    });
}

void AppController::updateInfo (const Song& song, const std::string& title, const std::string& artist, const std::string& album)
{
    const auto stored = current (song.id);
    if (! stored)
        return;
    try
    {
        save (withInfo (*stored, title, artist, album));
    }
    catch (const std::exception& error)
    {
        showError (error);
    }
}

void AppController::toggleFavorite (const Song& song)
{
    auto updated = song;
    updated.isFavorite = ! updated.isFavorite;
    save (updated);
}

bool AppController::canChangeSongFiles (const Song& song) const
{
    return ! (currentJob && currentJob->songID == song.id) && ! backingUpID && ! studioHooks().isProcessingTake()
           && ! studioHooks().isRecording();
}

void AppController::backupAndDelete (const Song& song, const juce::File& parent)
{
    if (! canChangeSongFiles (song))
        return;
    backingUpID = song.id;
    changed();
    executor.background ([this, song, parent, main = mainThread(), library = libraryManager.get()] {
        try
        {
            const auto folder = library->backupTakes (song, parent);
            main ([this, song, folder] {
                backingUpID.reset();
                deleteSong (song);
                if (onReveal)
                    onReveal (folder);
            });
        }
        catch (const std::exception& error)
        {
            main ([this, message = std::string (error.what())] {
                backingUpID.reset();
                showAlert ({ text (gc::tr ("Song kept in library")), message });
            });
        }
    });
}

void AppController::deleteSong (const Song& song)
{
    const auto stored = current (song.id);
    if (! canChangeSongFiles (song) || ! stored || stored->takes != song.takes)
    {
        showAlert ({ text (gc::tr ("Song kept in library")), text (gc::tr ("Check your recordings and try again.")) });
        return;
    }
    try
    {
        // Unload first: Windows cannot delete files the engine still maps.
        if (loadedID == song.id)
            unloadPlayer();
        libraryManager->deleteSong (song);
        if (selectedID == song.id)
            selectedID.reset();
    }
    catch (const std::exception& error)
    {
        showError (error);
    }
    reloadSongs();
}

void AppController::deleteStems (const Song& song)
{
    if (! canChangeSongFiles (song))
        return;
    if (loadedID == song.id)
        unloadPlayer();
    try
    {
        save (libraryManager->deleteStems (song));
    }
    catch (const std::exception& error)
    {
        showError (error);
    }
}

std::optional<juce::File> AppController::artworkFile (const Song& song) const { return libraryManager->artworkFile (song); }

void AppController::save (const Song& song)
{
    try
    {
        store->upsert (song);
        for (auto& existing : librarySongs)
            if (existing.id == song.id)
                existing = song;
    }
    catch (const std::exception& error)
    {
        showError (error);
    }
    changed();
}

// MARK: - Worker and separation

void AppController::chooseGoal (PracticeGoal newGoal)
{
    const auto goals = availableGoals (selection());
    if (std::find (goals.begin(), goals.end(), newGoal) == goals.end())
        return;
    setMode (modeFor (newGoal));
    qualityTier = selection().defaultTier (separationMode).value_or (qualityTier);
    goal = newGoal;
    changed();
}

void AppController::setMode (SeparationMode newMode)
{
    separationMode = newMode;
    if (goal && modeFor (*goal) != separationMode)
        goal.reset();
    qualityTier = selection().tier (separationMode, qualityTier).value_or (qualityTier);
    changed();
}

void AppController::setQuality (QualityTier tier)
{
    qualityTier = tier;
    changed();
}

void AppController::replaceWorker()
{
    connection = config.workerFactory ? config.workerFactory (options) : nullptr;
    if (! connection)
        status = { WorkerStatus::State::unavailable, {}, text (gc::tr ("The AI worker is not configured. See README → Worker setup.")) };
    changed();
}

void AppController::connectWorker()
{
    if (! connection)
        return;
    status = { WorkerStatus::State::connecting, {}, {} };
    changed();
    executor.background ([this, client = connection, main = mainThread()] {
        try
        {
            const auto info = client->hello();
            const auto models = client->listModels();
            main ([this, client, info, models] {
                if (connection != client)
                    return;
                catalog = models;
                if (const auto goals = availableGoals (selection()); ! goals.empty())
                    chooseGoal (goals.front());
                status = { WorkerStatus::State::ready, info, {} };
                changed();
            });
        }
        catch (const std::exception& error)
        {
            main ([this, client, message = std::string (error.what())] {
                if (connection != client)
                    return;
                status = { WorkerStatus::State::unavailable, {}, message };
                changed();
            });
        }
    });
}

void AppController::setWorkerOptions (const worker::WorkerOptions& newOptions)
{
    options = newOptions;
    if (config.settings != nullptr)
    {
        try
        {
            config.settings->set ("workerBackend", std::string (worker::toString (options.backend)));
            config.settings->set ("workerDevice", std::string (worker::toString (options.device)));
        }
        catch (const std::exception& error)
        {
            showError (error);
        }
    }
    if (currentJob)
    {
        restartWorkerAfterJob = true;
        return;
    }
    replaceWorker();
    connectWorker();
}

void AppController::startSeparation (const Song& requested)
{
    if (currentJob || ! connection || ! canChangeSongFiles (requested))
        return;
    const auto chosenModel = selection().model (separationMode, qualityTier);
    auto stored = current (requested.id);
    if (! chosenModel || ! stored)
        return;

    std::optional<PlaybackBookmark> bookmark;
    if (loadedID == stored->id)
    {
        bookmark = PlaybackBookmark { stored->id, player.currentTime(), loopRegion, playing };
        ++mixerSaveGeneration;
        ++practiceSaveGeneration;
        stored->mixer = mixerState;
        stored->practice = practiceSettings;
        save (*stored);
        unloadPlayer();
    }
    const auto preset = goal ? presetFor (*goal) : PracticePreset::originalMix;
    currentJob = SeparationJobState { stored->id, chosenModel->displayName, Date::now(), std::nullopt, std::nullopt };
    jobToken = process::CancelToken();
    changed();

    executor.background ([this, client = connection, library = store.get(), paths = appPaths, song = *stored, model = *chosenModel,
                          quality = qualityTier, preset, bookmark, token = *jobToken, main = mainThread()] {
        try
        {
            const worker::SeparationService service (*client, *library, paths);
            const auto updated = service.separate (song, model, quality, preset,
                                                   [this, main] (const worker::SeparationUpdate& update) {
                                                       main ([this, update] { applyUpdate (update); });
                                                   },
                                                   token);
            std::optional<std::vector<worker::SeparationModel>> models;
            try
            {
                models = client->listModels();
            }
            catch (const std::exception&)
            {
            }
            main ([this, updated, models] { separationFinished (updated, models); });
        }
        catch (const worker::WorkerClientError& error)
        {
            main ([this, id = song.id, bookmark, cancelled = error.kind() == worker::WorkerClientError::Kind::cancelled,
                   message = std::string (error.what())] { separationFailed (id, bookmark, cancelled, message); });
        }
        catch (const std::exception& error)
        {
            main ([this, id = song.id, bookmark, message = std::string (error.what())] {
                separationFailed (id, bookmark, false, message);
            });
        }
    });
}

void AppController::cancelSeparation()
{
    if (jobToken)
        jobToken->cancel();
}

void AppController::applyUpdate (const worker::SeparationUpdate& update)
{
    if (! currentJob)
        return;
    if (const auto* stage = std::get_if<worker::StageUpdate> (&update))
    {
        currentJob->stage = stage->stage;
        currentJob->fraction.reset();
    }
    else if (const auto* progress = std::get_if<worker::ProgressUpdate> (&update))
    {
        currentJob->stage = progress->stage;
        currentJob->fraction = progress->fraction;
    }
    else
    {
        currentJob->stage = worker::SeparationStage::finalizing;
    }
    changed();
}

void AppController::separationFinished (const Song& updated, std::optional<std::vector<worker::SeparationModel>> models)
{
    currentJob.reset();
    jobToken.reset();
    save (updated);
    if (models)
        catalog = *models;
    if (selectedID == updated.id)
        loadPlayer (updated);
    if (std::exchange (restartWorkerAfterJob, false))
    {
        replaceWorker();
        connectWorker();
    }
    changed();
}

void AppController::separationFailed (const Uuid& songID, const std::optional<PlaybackBookmark>& bookmark, bool cancelled,
                                      const std::string& message)
{
    currentJob.reset();
    jobToken.reset();
    if (const auto selected = selectedSong(); selected && selected->id == songID && selected->hasStems())
    {
        loadPlayer (*selected);
        if (bookmark && bookmark->canRestore (&*selected) && loadedID == songID)
        {
            setLoop (bookmark->loop);
            seek (bookmark->position);
            if (bookmark->wasPlaying)
                togglePlayback();
        }
    }
    if (std::exchange (restartWorkerAfterJob, false))
    {
        replaceWorker();
        connectWorker();
    }
    if (! cancelled)
        showAlert ({ text (gc::tr ("Separation failed")), message, true });
    changed();
}

void AppController::transcribeVocals (const Song& song, const std::string& language, TranscriptionHandler done,
                                      const process::CancelToken& cancel)
{
    const auto stems = libraryManager->stemFiles (song);
    const auto vocals = stems.find (StemKind::vocals);
    const auto main = mainThread();
    if (! connection || vocals == stems.end())
    {
        main ([done] { done (std::nullopt, std::make_exception_ptr (TranscriptionError (TranscriptionError::Kind::unavailable))); });
        return;
    }
    executor.background ([client = connection, input = vocals->second, language, duration = song.durationSeconds, done, cancel, main] {
        try
        {
            const auto lyrics = transcribedLyrics (client->transcribe (input, language, cancel), duration);
            main ([done, lyrics] { done (lyrics, nullptr); });
        }
        catch (const worker::WorkerClientError& error)
        {
            auto failure = error.kind() == worker::WorkerClientError::Kind::transcriptionUnavailable
                               ? std::make_exception_ptr (TranscriptionError (TranscriptionError::Kind::unavailable))
                               : std::current_exception();
            main ([done, failure] { done (std::nullopt, failure); });
        }
        catch (...)
        {
            main ([done, failure = std::current_exception()] { done (std::nullopt, failure); });
        }
    });
}

void AppController::searchLyrics (const std::string& title, const std::string& artist, double duration, LyricsSearchHandler done)
{
    executor.background ([search = lyricsSearch, title, artist, duration, done, main = mainThread()] {
        try
        {
            auto matches = search->search (title, artist, duration);
            main ([done, matches] { done (matches, nullptr); });
        }
        catch (...)
        {
            main ([done, failure = std::current_exception()] { done ({}, failure); });
        }
    });
}

// MARK: - Playback

void AppController::loadPlayer (const Song& song)
{
    if (! song.hasStems() || loadedID == song.id)
        return;
    studioHooks().stopRecording();
    studioHooks().finishSession();
    try
    {
        if (backingToken)
            backingToken->cancel();
        backingToken.reset();
        ++backingGeneration;
        backingBusy = false;
        player.load (libraryManager->stemFiles (song));
        const auto state = song.mixer ? *song.mixer : MixerState (stemKinds (song));
        mixerState = state;
        player.apply (state);
        practiceSettings = song.practice;
        player.setRate (practiceSettings.rate);
        player.setPitchSemitones (practiceSettings.pitchSemitones);
        loopRegion.reset();
        player.setLoop (std::nullopt);
        loadedID = song.id;
        playing = false;
        if (audioOutput != nullptr)
            audioOutput->songLoaded (player.sampleRate());
        reloadTakes();
        loadWaveform (song);
        prepareAnalysis (song);
        if (state.stabilizeBacking)
            playBacking (true, song);
        if (state.vocalLeveling)
            playVocals (true, song);
    }
    catch (const std::exception& error)
    {
        unloadPlayer();
        showError (error);
    }
    changed();
}

void AppController::unloadPlayer()
{
    studioHooks().stopRecording();
    studioHooks().finishSession();
    if (backingToken)
        backingToken->cancel();
    backingToken.reset();
    ++backingGeneration;
    backingBusy = false;
    player.unload();
    loadedID.reset();
    mixerState.reset();
    playing = false;
    peaks.clear();
    loopRegion.reset();
    ++waveformGeneration;
    ++analysisGeneration;
    ++clickGeneration;
    songAnalysis.reset();
    analysing = false;
    if (audioOutput != nullptr)
        audioOutput->songUnloaded();
    changed();
}

void AppController::dispatchNotifications() { player.dispatchNotifications(); }

void AppController::loadWaveform (const Song& song)
{
    const auto generation = ++waveformGeneration;
    peaks.clear();
    std::vector<juce::File> files;
    for (const auto& [kind, file] : libraryManager->stemFiles (song))
        files.push_back (file);
    const auto cache = appPaths.songDirectory (song.id).getChildFile (juce::String::fromUTF8 (waveformCacheName (song).c_str()));
    executor.background ([this, files, cache, generation, id = song.id, main = mainThread()] {
        auto result = readPeaks (cache);
        if (! result)
        {
            try
            {
                result = audio::Waveform::peaks (files, 1600);
            }
            catch (const std::exception&)
            {
                result = std::vector<float> {};
            }
            if (! result->empty())
                writePeaks (cache, *result);
        }
        main ([this, generation, id, peaksRead = *result] {
            if (generation != waveformGeneration || loadedID != id)
                return;
            peaks = peaksRead;
            changed();
        });
    });
}

void AppController::persistPractice()
{
    if (! loadedID)
        return;
    const auto generation = ++practiceSaveGeneration;
    executor.postAfter (400, [this, guard = std::weak_ptr<int> (alive), generation, id = *loadedID, settings = practiceSettings] {
        if (guard.expired() || generation != practiceSaveGeneration)
            return;
        if (auto song = current (id))
        {
            song->practice = settings;
            save (*song);
        }
    });
}

void AppController::setRate (float rate)
{
    studioHooks().stopRecording();
    player.setRate (rate);
    practiceSettings.rate = player.rate();
    persistPractice();
    changed();
}

void AppController::setPitch (float semitones)
{
    studioHooks().stopRecording();
    player.setPitchSemitones (std::round (semitones));
    practiceSettings.pitchSemitones = player.pitchSemitones();
    persistPractice();
    changed();
}

void AppController::setLoop (const std::optional<LoopRegion>& region)
{
    if (region)
        studioHooks().stopRecording();
    loopRegion = region;
    player.setLoop (region);
    changed();
}

std::optional<LoopRegion> AppController::clamped (const std::optional<LoopRegion>& region) const
{
    if (! region)
        return std::nullopt;
    return LoopRegion::make (std::max (0.0, region->start()), std::min (player.duration(), region->end()));
}

void AppController::markLoopStart()
{
    const auto now = player.currentTime();
    setLoop (clamped (LoopRegion::make (now, std::max (loopRegion ? loopRegion->end() : 0.0, now + 4))));
}

void AppController::markLoopEnd()
{
    const auto now = player.currentTime();
    const auto start = std::min (loopRegion ? loopRegion->start() : std::numeric_limits<double>::infinity(), std::max (0.0, now - 4));
    setLoop (clamped (LoopRegion::make (start, now)));
}

void AppController::saveCurrentLoop()
{
    if (! loopRegion || ! loadedID)
        return;
    auto song = current (*loadedID);
    if (! song)
        return;
    song->loops.push_back (SavedLoop::make (song->nextLoopName (text (gc::tr ("Loop"))), *loopRegion));
    save (*song);
}

void AppController::activate (const SavedLoop& saved)
{
    setLoop (saved.region);
    seek (saved.region.start());
    if (! player.isPlaying())
        togglePlayback();
}

void AppController::rename (const SavedLoop& saved, const std::string& name, const Song& song)
{
    const auto trimmed = trimWhitespaceAndNewlines (name);
    auto stored = current (song.id);
    if (trimmed.empty() || ! stored)
        return;
    for (auto& loop : stored->loops)
        if (loop.id == saved.id)
        {
            loop.name = trimmed;
            save (*stored);
            return;
        }
}

void AppController::remove (const SavedLoop& saved, const Song& song)
{
    auto stored = current (song.id);
    if (! stored)
        return;
    std::erase_if (stored->loops, [&] (const SavedLoop& loop) { return loop.id == saved.id; });
    save (*stored);
}

void AppController::applyPreset (PracticePreset preset)
{
    updateMixer ([preset] (MixerState& state) { state = gc::apply (preset, state); });
}

void AppController::markPracticed()
{
    if (! loadedID)
        return;
    if (auto song = current (*loadedID))
    {
        song->lastPracticed = Date::now();
        save (*song);
    }
}

void AppController::togglePlayback()
{
    if (! loadedID)
        return;
    if (player.isPlaying())
    {
        studioHooks().stopRecording();
        player.pause();
        studioHooks().playbackStopped();
    }
    else
    {
        player.play();
        markPracticed();
        studioHooks().playbackStarted (*loadedID);
    }
    playing = player.isPlaying();
    changed();
}

void AppController::stopPlayback()
{
    studioHooks().stopRecording();
    player.stop();
    studioHooks().playbackStopped();
    playing = false;
    changed();
}

void AppController::seek (double seconds)
{
    studioHooks().stopRecording();
    player.seek (seconds);
    changed();
}

// MARK: - Takes

namespace
{
    std::map<Uuid, float> takeVolumes (const Song& song)
    {
        std::map<Uuid, float> volumes;
        for (const auto& take : song.takes)
            volumes[take.id] = take.effectiveVolume();
        return volumes;
    }
} // namespace

void AppController::reloadTakes()
{
    if (! loadedID)
        return;
    const auto song = current (*loadedID);
    if (! song)
        return;
    try
    {
        player.setTakes (libraryManager->takeFiles (*song));
        player.setTakeVolumes (takeVolumes (*song));
    }
    catch (const std::exception& error)
    {
        showError (error);
    }
}

void AppController::updateTake (const Take& take, const Song& song, const std::function<void (Take&)>& change)
{
    auto stored = current (song.id);
    if (! stored)
        return;
    const auto found = std::find_if (stored->takes.begin(), stored->takes.end(), [&] (const Take& t) { return t.id == take.id; });
    if (found == stored->takes.end())
        return;
    change (*found);
    save (*stored);
    if (stored->id == loadedID)
        player.setTakeVolumes (takeVolumes (*stored));
}

void AppController::deleteTake (const Take& take, const Song& song)
{
    const auto stored = current (song.id);
    if (! stored)
        return;
    try
    {
        // Stop playing the take's file first (Windows cannot delete a mapped file).
        if (stored->id == loadedID)
        {
            auto files = libraryManager->takeFiles (*stored);
            files.erase (take.id);
            player.setTakes (files);
        }
        libraryManager->deleteTake (take, *stored);
        reloadSongs();
        if (stored->id == loadedID)
            reloadTakes();
    }
    catch (const std::exception& error)
    {
        showError (error);
    }
}

void AppController::updateMixer (const std::function<void (MixerState&)>& transform)
{
    if (! mixerState || ! loadedID)
        return;
    const auto id = *loadedID;
    const auto previous = *mixerState;
    auto state = previous;
    transform (state);
    mixerState = state;
    player.apply (state);
    if (const auto song = current (id))
    {
        if (state.stabilizeBacking != previous.stabilizeBacking)
            playBacking (state.stabilizeBacking, *song);
        if (state.vocalLeveling != previous.vocalLeveling)
            playVocals (state.vocalLeveling, *song);
    }
    const auto generation = ++mixerSaveGeneration;
    executor.postAfter (400, [this, guard = std::weak_ptr<int> (alive), generation, id, state] {
        if (guard.expired() || generation != mixerSaveGeneration)
            return;
        if (auto song = current (id))
        {
            song->mixer = state;
            save (*song);
        }
    });
    changed();
}

// MARK: - Feedback

void AppController::dismissAlert()
{
    currentAlert.reset();
    changed();
}

void AppController::showError (const std::exception& error)
{
    DBG ("AppController: " << error.what());
    showAlert ({ text (gc::tr ("Something went wrong")), error.what() });
}

void AppController::showAlert (AlertContent content)
{
    currentAlert = std::move (content);
    changed();
}

juce::File AppController::workerLog() const { return appPaths.logs().getChildFile ("worker.log"); }
} // namespace gc::app
