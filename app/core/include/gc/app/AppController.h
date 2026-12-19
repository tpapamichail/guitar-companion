#pragma once

#include "gc/analysis/SongAnalysis.h"
#include "gc/analysis/TapTempo.h"
#include "gc/analysis/Transcription.h"
#include "gc/app/AppControllerSupport.h"
#include "gc/audio/PlaybackEngine.h"
#include "gc/domain/ModelSelection.h"
#include "gc/domain/PracticeData.h"
#include "gc/domain/PracticeSessionState.h"
#include "gc/domain/Song.h"
#include "gc/export/ExportFormat.h"
#include "gc/export/ExportSelection.h"
#include "gc/import/AudioDecoders.h"
#include "gc/import/AudioImporter.h"
#include "gc/import/LyricsSearch.h"
#include "gc/import/URLDownloader.h"
#include "gc/library/AppPaths.h"
#include "gc/library/LibraryManager.h"
#include "gc/library/LibraryQuery.h"
#include "gc/library/LibraryStore.h"
#include "gc/persist/SettingsStore.h"
#include "gc/process/CancelToken.h"
#include "gc/worker/SeparationService.h"
#include "gc/worker/WorkerLaunch.h"

#include <juce_core/juce_core.h>

#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gc::app
{
struct AlertContent
{
    std::string title;
    std::string message;
    /** Offer to reveal the worker log (separation failures). */
    bool offerLog = false;
};

struct WorkerStatus
{
    enum class State
    {
        connecting,
        ready,
        unavailable
    };

    State state = State::connecting;
    /** For `ready`. */
    worker::WorkerInfo info;
    /** For `unavailable`: why. */
    std::string message;
};

/** The running separation (Swift `AppModel.Job`). */
struct SeparationJobState
{
    Uuid songID;
    std::string modelName;
    Date started;
    std::optional<worker::SeparationStage> stage;
    std::optional<double> fraction;
};

/** The sidebar selection mapped onto the library query. */
struct SidebarItem
{
    enum class Kind
    {
        section,
        artist,
        statistics
    };

    Kind kind = Kind::section;
    LibrarySection section = LibrarySection::all;
    std::string artist;

    static SidebarItem forSection (LibrarySection s) { return { Kind::section, s, {} }; }
    static SidebarItem forArtist (std::string name) { return { Kind::artist, LibrarySection::all, std::move (name) }; }
    static SidebarItem statistics() { return { Kind::statistics, LibrarySection::all, {} }; }

    friend bool operator== (const SidebarItem&, const SidebarItem&) = default;
};

enum class PracticeDisplay
{
    diagrams,
    lyrics,
    songbook
};

/** What AppController needs from the outside world (all optional). */
struct AppControllerOptions
{
    /** Creates the worker connection for a backend/device choice; nullptr
        when no worker interpreter is configured. */
    using WorkerFactory = std::function<std::shared_ptr<worker::WorkerConnection> (const worker::WorkerOptions&)>;
    /** argv prefix of an optional tool, or nullopt when it is not installed. */
    using ToolFinder = std::function<std::optional<std::vector<std::string>>()>;
    /** Downloads `address` with yt-dlp (`tool`) into `work`. */
    using WebDownloader = std::function<URLDownloader::Download (const std::vector<std::string>& tool, const WebAddress& address,
                                                                 const juce::File& work, DownloadPermission permission,
                                                                 const process::CancelToken& cancel)>;

    /** Empty: the worker is not configured. */
    WorkerFactory workerFactory;
    /** Holds `workerBackend` / `workerDevice` (plan §4.7); optional. */
    persist::SettingsStore* settings = nullptr;
    /** Defaults: `process::ToolLocator` in the fixed directories. */
    ToolFinder ffmpeg;
    ToolFinder ytDlp;
    /** Default: `URLDownloader::download`. */
    WebDownloader webDownloader;
    /** LRCLIB transport; default `LyricsSearch::httpTransport()`. */
    LyricsSearch::Transport lyricsTransport;
    std::string appVersion = "0.1.0";
    /** Monotonic seconds for tap tempo; default `juce::Time::getMillisecondCounterHiRes`. */
    std::function<double()> uptime;
    DecoderOptions decoders;
    /** Where web downloads get their temporary folders (default: the system temp folder). */
    juce::File temporaryDirectory;
    /** Connects the worker in the constructor (Swift `Task { await connectWorker() }`). */
    bool connectWorkerOnStart = true;
};

/** Non-GUI port of the Swift `AppModel` (+Analysis, +URLImport, +VocalLeveling):
    the app's state and every flow behind the windows, testable without
    components.

    Threads. Every public method belongs to the message thread, and listeners
    are called there. Blocking work (imports, worker requests, analysis, click
    files, waveforms, vocal leveling, backing, exports, downloads) runs through
    `Executor::background`; its results come back through `Executor::post` and
    are dropped when the state they were meant for has moved on (another song,
    a newer request). The destructor cancels running work and waits for it.

    The controller opens the library itself; the engine and the executor are
    referenced and must outlive it. */
class AppController
{
public:
    using WorkerFactory = AppControllerOptions::WorkerFactory;
    using ToolFinder = AppControllerOptions::ToolFinder;
    using WebDownloader = AppControllerOptions::WebDownloader;
    using Options = AppControllerOptions;

    class Listener
    {
    public:
        virtual ~Listener() = default;
        /** Something observable changed. */
        virtual void appControllerChanged() = 0;
    };

    /** @throws LibraryStoreError when the library cannot be opened, std::runtime_error
                when its folders cannot be created. */
    AppController (AppPaths paths, audio::PlaybackEngine& engine, Executor& executor, Options options = {});
    ~AppController();

    AppController (const AppController&) = delete;
    AppController& operator= (const AppController&) = delete;

    void addListener (Listener* listener);
    void removeListener (Listener* listener);

    void setStudio (StudioHooks* studio);
    /** The studio set with `setStudio`, or a no-op one. */
    StudioHooks& studioHooks() const;
    void setAudioOutput (AudioOutput* output);

    const AppPaths& paths() const { return appPaths; }
    LibraryManager& manager() { return *libraryManager; }
    audio::PlaybackEngine& engine() { return player; }

    // MARK: Library

    const std::vector<Song>& songs() const { return librarySongs; }
    std::vector<Song> visibleSongs() const;
    const LibraryQuery& query() const { return libraryQuery; }
    void setQuery (LibraryQuery query);
    const std::optional<Uuid>& selectedSongID() const { return selectedID; }
    void selectSong (std::optional<Uuid> id);
    std::optional<Song> selectedSong() const;
    std::optional<Song> song (const Uuid& id) const;

    SidebarItem sidebarSelection() const;
    void setSidebarSelection (const SidebarItem& item);
    bool showStatistics() const { return statisticsShown; }

    bool focusMode() const { return focus; }
    void setFocusMode (bool on);
    PracticeDisplay practiceDisplay() const { return display; }
    void setPracticeDisplay (PracticeDisplay value);
    bool editingLyrics() const { return lyricsEditing; }
    void setEditingLyrics (bool on);
    bool showGuitarPanel() const { return guitarPanelShown; }
    void setShowGuitarPanel (bool on);

    void reloadSongs();
    /** Imports in the background; selects the last imported song and reports failures together. */
    void importFiles (const std::vector<juce::File>& files);
    bool importInProgress() const { return importing; }

    const std::optional<Uuid>& editingInfoID() const { return editingInfo; }
    void setEditingInfoID (std::optional<Uuid> id);
    void updateInfo (const Song& song, const std::string& title, const std::string& artist, const std::string& album);
    void toggleFavorite (const Song& song);
    bool canChangeSongFiles (const Song& song) const;
    /** Copies the takes into a new folder of `parent` (chosen by the user), then deletes the song. */
    void backupAndDelete (const Song& song, const juce::File& parent);
    const std::optional<Uuid>& backingUpSongID() const { return backingUpID; }
    /** Refused (with an alert) when `song` is stale: its takes differ from the stored ones. */
    void deleteSong (const Song& song);
    void deleteStems (const Song& song);
    std::optional<juce::File> artworkFile (const Song& song) const;
    void save (const Song& song);

    // MARK: Worker and separation

    const WorkerStatus& workerStatus() const { return status; }
    const std::vector<worker::SeparationModel>& models() const { return catalog; }
    ModelSelection selection() const { return ModelSelection (catalog); }
    const std::optional<PracticeGoal>& practiceGoal() const { return goal; }
    void chooseGoal (PracticeGoal goal);
    SeparationMode mode() const { return separationMode; }
    void setMode (SeparationMode mode);
    QualityTier quality() const { return qualityTier; }
    void setQuality (QualityTier tier);
    const std::optional<SeparationJobState>& job() const { return currentJob; }

    void connectWorker();
    const worker::WorkerOptions& workerOptions() const { return options; }
    /** Saves the backend/device choice and restarts the worker with it (after
        the running separation, if any). */
    void setWorkerOptions (const worker::WorkerOptions& options);

    void startSeparation (const Song& song);
    void cancelSeparation();

    using TranscriptionHandler = std::function<void (std::optional<std::string> lyrics, std::exception_ptr error)>;
    /** Transcribes the vocals stem to LRC; `done` runs on the message thread with the
        lyrics or the error (`TranscriptionError::unavailable` without a worker,
        a vocals stem or the capability; `WorkerClientError::cancelled`). */
    void transcribeVocals (const Song& song, const std::string& language, TranscriptionHandler done,
                           const process::CancelToken& cancel = {});

    using LyricsSearchHandler = std::function<void (std::vector<LyricsSearch::Match> matches, std::exception_ptr error)>;
    /** One shared LRCLIB client (its throttle covers every search). */
    void searchLyrics (const std::string& title, const std::string& artist, double duration, LyricsSearchHandler done);

    // MARK: Playback

    const std::optional<Uuid>& loadedSongID() const { return loadedID; }
    bool isPlaying() const { return playing; }
    const std::optional<MixerState>& mixer() const { return mixerState; }
    const std::vector<float>& waveform() const { return peaks; }
    const std::optional<LoopRegion>& loop() const { return loopRegion; }
    const PracticeSettings& practice() const { return practiceSettings; }

    void loadPlayer (const Song& song);
    void unloadPlayer();
    /** Delivers the engine's end-of-song notification; call it from the UI timer. */
    void dispatchNotifications();

    void setRate (float rate);
    void setPitch (float semitones);
    void setLoop (const std::optional<LoopRegion>& region);
    /** Marks A at the playhead; B defaults to the old B or A + 4 s. */
    void markLoopStart();
    /** Marks B at the playhead; A defaults to the old A or B − 4 s. */
    void markLoopEnd();
    void saveCurrentLoop();
    void activate (const SavedLoop& saved);
    void rename (const SavedLoop& saved, const std::string& name, const Song& song);
    void remove (const SavedLoop& saved, const Song& song);
    void applyPreset (PracticePreset preset);
    void togglePlayback();
    void stopPlayback();
    void seek (double seconds);
    double currentTime() const { return player.currentTime(); }

    void reloadTakes();
    void updateTake (const Take& take, const Song& song, const std::function<void (Take&)>& change);
    void deleteTake (const Take& take, const Song& song);

    /** Applies `transform` to the mixer at once and saves it 400 ms after the last change. */
    void updateMixer (const std::function<void (MixerState&)>& transform);

    // MARK: Analysis, metronome and count-in (AppControllerAnalysis.cpp)

    const std::optional<SongAnalysis>& analysis() const { return songAnalysis; }
    bool analysisInProgress() const { return analysing; }
    void prepareAnalysis (const Song& song);
    void reanalyze();
    void updateAnalysis (const std::function<void (SongAnalysis&)>& transform);
    void setTempo (double bpm);
    void adjustTempo (const std::function<double (double)>& transform);
    void followTempoChanges (bool enabled);
    void tap();
    void setBeatOneAtPlayhead();
    void setKey (const std::optional<MusicalKey>& key);
    void resetAnalysisCorrections();
    void setMetronome (bool on);
    void setCountIn (int bars);
    void setClickVolume (float volume);
    /** Pushes the grid to the player: count-in and the click track file (written in the background). */
    void applyAnalysisToPlayer();
    /** Chord or key as heard after the practice transposition. */
    int transposition() const;

    // MARK: Vocal leveling, backing, mixes and export (AppControllerMix.cpp)

    void setVocalLeveling (bool on);
    bool isLevelingVocals() const { return levelingVocals; }
    /** True while the backing lanes are being swapped (Swift `backingTask != nil`). */
    bool backingInProgress() const { return backingBusy; }
    void playBacking (bool stabilized, const Song& song);
    void playVocals (bool leveled, const Song& song);

    void saveCurrentMix();
    void apply (const SavedMix& mix);
    void rename (const SavedMix& mix, const std::string& name, const Song& song);
    void remove (const SavedMix& mix, const Song& song);

    /** Render exports at the current practice speed and pitch. */
    bool exportWithPracticeSettings = false;
    bool mp3Available() const;
    bool exportInProgress() const { return exporting; }
    /** Exports to `destination` (chosen by the user). */
    void exportSong (const Song& song, const ExportSelection& selection, ExportFormat format, const juce::File& destination);
    /** Every stem as its own file in a new folder `<title> - Stems[ n]` inside `parent`
        (existing files are never replaced). */
    void exportAllStems (const Song& song, ExportFormat format, const juce::File& parent);
    /** Called (message thread) with a file or folder to show in the file browser. */
    std::function<void (const juce::File&)> onReveal;

    // MARK: Web import (AppControllerImport.cpp)

    /** yt-dlp, usable only together with FFmpeg (audio is decoded to WAV). */
    std::optional<std::vector<std::string>> ytDlp() const;
    bool urlImportInProgress() const { return webImportToken.has_value(); }
    bool isURLImportPresented() const { return urlImportPresented; }
    void setURLImportPresented (bool on);
    /** Downloads into a temporary folder, imports the file like a local one and removes
        the download. `permission` is the user's confirmation asked by the UI. */
    void importFromWeb (const std::string& text, DownloadPermission permission);
    void cancelWebImport();

    // MARK: Feedback

    const std::optional<AlertContent>& alert() const { return currentAlert; }
    void dismissAlert();
    void showError (const std::exception& error);
    void showAlert (AlertContent alert);
    juce::File workerLog() const;

private:
    using Alive = std::shared_ptr<int>;

    /** Posts work to the message thread unless the controller is gone by then.
        A copy is safe to use from background work (it does not touch `this`). */
    struct MainThread
    {
        Executor* executor = nullptr;
        std::weak_ptr<int> alive;
        void operator() (std::function<void()> work) const;
    };
    MainThread mainThread() const { return { &executor, alive }; }
    void changed();
    std::optional<Song> current (const Uuid& id) const;
    void persistPractice();
    void markPracticed();
    void loadWaveform (const Song& song);
    void applyUpdate (const worker::SeparationUpdate& update);
    void separationFinished (const Song& updated, std::optional<std::vector<worker::SeparationModel>> models);
    void separationFailed (const Uuid& songID, const std::optional<PlaybackBookmark>& bookmark, bool cancelled,
                           const std::string& message);
    void storeAnalysis (const SongAnalysis& result, const Uuid& songID);
    std::optional<LoopRegion> clamped (const std::optional<LoopRegion>& region) const;
    std::optional<MixerState> exportMixer (const Song& song) const;
    void runExport (const Song& song, std::vector<std::pair<MixerState, juce::File>> jobs, ExportFormat format,
                    const juce::File& reveal);
    void replaceWorker();
    std::optional<std::vector<std::string>> ffmpegTool() const;

    AppPaths appPaths;
    audio::PlaybackEngine& player;
    Executor& executor;
    Options config;
    std::unique_ptr<LibraryStore> store;
    std::unique_ptr<LibraryManager> libraryManager;
    std::unique_ptr<AudioImporter> importer;
    std::shared_ptr<LyricsSearch> lyricsSearch;
    std::shared_ptr<worker::WorkerConnection> connection;
    worker::WorkerOptions options;
    bool restartWorkerAfterJob = false;
    juce::ListenerList<Listener> listeners;
    mutable StudioHooks noStudio;
    StudioHooks* studio = nullptr;
    AudioOutput* audioOutput = nullptr;
    Alive alive = std::make_shared<int> (0);

    // Library
    std::vector<Song> librarySongs;
    LibraryQuery libraryQuery;
    std::optional<Uuid> selectedID;
    bool statisticsShown = false;
    bool focus = false;
    PracticeDisplay display = PracticeDisplay::diagrams;
    bool lyricsEditing = false;
    bool guitarPanelShown = false;
    bool importing = false;
    std::optional<Uuid> editingInfo;
    std::optional<Uuid> backingUpID;

    // Worker and separation
    WorkerStatus status;
    std::vector<worker::SeparationModel> catalog;
    std::optional<PracticeGoal> goal;
    SeparationMode separationMode = SeparationMode::vocals;
    QualityTier qualityTier = QualityTier::max;
    std::optional<SeparationJobState> currentJob;
    std::optional<process::CancelToken> jobToken;

    // Playback
    std::optional<Uuid> loadedID;
    bool playing = false;
    std::optional<MixerState> mixerState;
    std::vector<float> peaks;
    std::optional<LoopRegion> loopRegion;
    PracticeSettings practiceSettings;
    std::uint64_t mixerSaveGeneration = 0, practiceSaveGeneration = 0, waveformGeneration = 0;

    // Analysis
    std::optional<SongAnalysis> songAnalysis;
    bool analysing = false;
    std::uint64_t analysisGeneration = 0, clickGeneration = 0;
    TapTempo tapTempo;

    // Mix
    bool levelingVocals = false;
    bool backingBusy = false;
    std::uint64_t backingGeneration = 0;
    std::optional<process::CancelToken> backingToken;
    bool exporting = false;

    // Web import
    bool urlImportPresented = false;
    std::optional<process::CancelToken> webImportToken;

    std::optional<AlertContent> currentAlert;
};
} // namespace gc::app
