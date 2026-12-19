# JUCE port plan

Status: all work packages done (WP0–WP21); parity audit in §7, hardware checks
still open (§6). Branch `feature/juce-port`. The Swift app (`Sources/`, `Tests/`,
`Package.swift`, `scripts/build-app.sh`, `scripts/test.sh`) stays untouched while
both apps exist.

Goal: a cross-platform (macOS arm64, Windows x64, Linux x64) JUCE 8 C++ app with
feature parity for ROADMAP Phases 1–5 (plus the optional web import and the
lyrics features already in the Swift code). It must read and write the same
library as the Swift app, with tests passing in GitHub Actions on all three OSes. It
must ship as standalone, unsigned packages with an embedded Python worker.

Everything below was checked against the code on this branch (commit `44a43e8`).
The persistence shapes in §4 were also confirmed by running the Swift
`JSONEncoder`/`JSONDecoder` on a fully populated `Song`. That check ran in a
throw-away SwiftPM package outside the repository (see WP1). Statements
marked **(unverified)** still need checking in the named work package.

## 0. Resolved open questions (orchestrator, 2026-12-19)

1. **CUDA**: packages ship torch-cpu; GPU support is an optional in-app
   download ("Install GPU support") into the worker runtime. Not required for
   "done" beyond a documented, tested install path.
2. **Lyrics transcription off MLX**: WP11b adds a torch transcription path
   (Whisper via a torch library verified in the venv) if it fits; otherwise the
   feature is hidden on backends without it, with the capability reported by
   the worker (never hard-coded per OS).
3. **Licence**: `app/` is AGPL-3.0 (JUCE); the rest of the repo stays MIT.
4. **"Mac" wording**: neutral or per-OS wording is approved; update en and el
   together.
5. **JUCE version**: stay on JUCE 8 (pinned tag in WP0).

---

## 1. Target architecture

```
┌─────────────────────────── GuitarCompanion (JUCE 8 app, C++20) ───────────────────────────┐
│ gui/  (gc_ui static lib + executable)                                                     │
│   GuitarCompanionApplication (JUCEApplication) · MainWindow · GuitarWindow · SettingsWindow │
│   Components: Sidebar · SongList · SongDetail (SeparationSetup/Progress, Practice, Mixer,  │
│   Takes) · Statistics · Guitar panel (input, tuner, effects, plug-in editor) · Transport   │
│   LookAndFeel (light/dark) · CommandRegistry (shortcuts) · DebugAutomation (snapshots)     │
│   Resources: i18n/el.txt (ported from el.lproj/Localizable.strings), icon                  │
├────────────────────────────────────────────────────────────────────────────────────────────┤
│ hosting/ (gc_hosting static lib, no own UI)                                                │
│   AudioHost (one juce::AudioDeviceManager, one AudioIODeviceCallback: player + rig)        │
│   PluginCatalog (VST3 all OS, AU macOS, LV2 Linux; scan cache) · PluginSlot (rig insert)   │
│   DeviceList (inputs, channels, buffer sizes)                                              │
├────────────────────────────────────────────────────────────────────────────────────────────┤
│ core/ (gc_core static lib: no GUI, no plug-in hosting, fully unit-tested)                  │
│   domain    Song, StemKind, MixerState, PracticeData, LoopRegion, Take, PracticeStats ... │
│   persist   SongCodec (JSON ↔ domain, Swift-compatible), SettingsStore                     │
│   library   AppPaths (per OS), LibraryStore (SQLite), LibraryManager, LibraryQuery         │
│   import    AudioSniffer, AudioDecoders, MetadataReader, Artwork, AudioImporter,           │
│             URLDownloader (yt-dlp), LyricsSearch (LRCLIB)                                  │
│   process   ChildProcess (reproc++, argv only, explicit env), ToolLocator                  │
│   worker    WorkerProtocol, WorkerClient, WorkerLocator, SeparationService                 │
│   audio     PlaybackEngine (lanes, loops, crossfade, click, count-in, takes, meters),      │
│             Stretcher (Signalsmith Stretch), Limiter, ClickTrack, Waveform,                │
│             VocalLeveler, BackingStabilizer                                                │
│   analysis  SpectralFrames (pffft), Tempo, BeatTracker, Chromagram/Key, Chord, Meter,      │
│             SongAnalysis, ChordGuide, GuitarShape, MetronomeBeat, TapTempo, Lyrics         │
│   export    MixdownExporter, ExportSelection, TimePitchRenderer                            │
│   studio    RigChain (gain/EQ/drive/delay/reverb), PitchDetector/Tuner, TakeRecorder,      │
│             TakeRenderer, InputSession                                                     │
│   app       AppController, StudioController (state + wiring, no Components)                │
└───────────────────────────────────────┬────────────────────────────────────────────────────┘
                                        │ stdin/stdout JSON Lines v1 (docs/WORKER_PROTOCOL.md,
                                        │ backward-compatible extension, §3 #3)
┌───────────────────────────────────────▼────────────────────────────────────────────────────┐
│ gc_worker (Python 3.12, uv, child process)                                                 │
│   server → engine → backend:  mlx_backend (Apple Silicon, mlx-audio-separator)             │
│                               torch_backend (all OS, python-audio-separator, CPU/CUDA)     │
└────────────────────────────────────────────────────────────────────────────────────────────┘
```

### 1.1 Folder and target layout

New top-level folder **`app/`** (self-contained CMake project; nothing in it is
built by SwiftPM):

```
app/
  CMakeLists.txt            project(GuitarCompanion), options, subdirectories
  CMakePresets.json         debug / release presets per OS (Ninja)
  LICENSE                   AGPL-3.0 (required by JUCE's AGPL licence for this app)
  cmake/
    Dependencies.cmake      every FetchContent pin (tags + hashes)
    JuceAggregate.cmake     gc_juce static aggregate of JUCE modules + JUCE_* defines
    CompilerWarnings.cmake
    CheckCoreIncludes.cmake fails the build if core/ includes GUI/hosting JUCE modules
    Packaging.cmake         install rules used by the packaging scripts
  core/
    include/gc/<area>/*.h   public headers (area = domain, persist, library, import, process,
                            worker, audio, analysis, export, studio, app, support)
    src/<area>/*.cpp
  hosting/
    include/gc/hosting/*.h, src/*.cpp
  gui/
    include/gc/gui/*.h, src/*.cpp, src/Main.cpp
  resources/
    i18n/el.txt             JUCE LocalisedStrings file, generated once from el.lproj
    icon/AppIcon-1024.png   copied from Resources/
  tests/
    CMakeLists.txt          gc_tests (Catch2) + gc_test_plugin (tiny VST3 gain plug-in)
    support/                TestSupport.h/.cpp (makeTempDir, writeTone, audioLevelDB, audioPeak)
    fixtures/               copies of Tests/GuitarCompanionCoreTests/Fixtures + golden/*.json, golden/library.sqlite
    <area>/*Tests.cpp       one file per ported Swift test file (same base name)
  tools/
    swift-compat/           out-of-tree SwiftPM package (path dependency on the repo root) that
                            decodes C++-written fixtures with the real Swift types (macOS CI only)
  packaging/
    macos/  windows/  linux/   Info.plist template, Inno Setup / CPack config, AppImage recipe
scripts/
  test-juce.sh              single entry point: configure, build, run Catch2, localisation check, pytest
  build-juce-app.sh         release build + optional embedded worker (EMBED_WORKER=1)
  bundle-worker.py          cross-platform replacement for bundle-worker.sh (the .sh stays for the Swift app)
  convert-strings.py        Localizable.strings → JUCE LocalisedStrings
  check-localization-juce.py tr("…") keys in app/gui vs app/resources/i18n/el.txt
.github/workflows/juce.yml  macOS / Windows / Linux build + test (+ release packaging job)
```

The test fixtures are copied (not referenced) so `app/` stays self-contained after the Swift
app is removed. They are synthetic and smaller than 1 MB.

### 1.2 CMake structure

* `cmake -S app -B build/juce/<preset> -G Ninja`. CMake 4.5.1, Ninja 1.13.2 and Apple
  clang 21.0.0 (Command Line Tools) are installed locally; `xcode-select -p` is
  `/Library/Developer/CommandLineTools`. Nothing in this plan uses `xcodebuild`, `actool`,
  `ibtool` or an Xcode project: `juce_add_gui_app` creates the `.app` bundle and Info.plist
  with the Ninja generator; `juceaide` (built at configure time with the host compiler) makes
  the `.icns`; `Rez` (needed only to *build* AU plug-ins, not to host them) is present in the
  CLT anyway; `hdiutil`, `codesign` (ad-hoc), `install_name_tool` and `iconutil` ship with
  macOS/CLT. **(unverified: JUCE 8 against the macOS 27.2 SDK; WP0 checks it. If it fails,
  build against the local `MacOSX26.5.sdk` with `CMAKE_OSX_SYSROOT`.)**
* Targets:
  * `gc_sqlite` (STATIC, C): SQLite amalgamation with `SQLITE_THREADSAFE=1` (serialized,
    matching `SQLITE_OPEN_FULLMUTEX`) and otherwise default options, like the system SQLite.
  * `gc_juce` (STATIC): the only target that links the JUCE module INTERFACE targets
    (`juce_core juce_events juce_data_structures juce_audio_basics juce_audio_formats
    juce_audio_devices juce_dsp juce_graphics juce_gui_basics juce_gui_extra
    juce_audio_processors juce_audio_utils`). JUCE modules compile their sources into every
    consumer, so a single aggregate avoids duplicate symbols. Defines:
    `JUCE_WEB_BROWSER=0 JUCE_USE_CURL=1 (Linux, for LRCLIB HTTPS) JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_USE_FLAC=1 JUCE_USE_WINDOWS_MEDIA_FORMAT=1 JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=1 (APPLE) JUCE_PLUGINHOST_LV2=1 (Linux) JUCE_REPORT_APP_USAGE=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1`.
  * `gc_core` (STATIC): links `gc_juce`, `gc_sqlite`, nlohmann_json, utf8proc, TagLib,
    reproc++, pffft, signalsmith-stretch. `CheckCoreIncludes.cmake` (a CTest) greps
    `core/` and fails on `juce_gui_*`, `juce_graphics`, `juce_audio_processors`,
    `juce_audio_utils`. The exception is `core/src/import/Artwork.cpp`, which may use
    `juce_graphics` image codecs. That is the only allowed use, and it is listed in the check.
  * `gc_hosting` (STATIC): `gc_core` + plug-in hosting.
  * `gc_ui` (STATIC): Components, LookAndFeel, commands, debug automation.
  * `GuitarCompanion` (`juce_add_gui_app`): `gui/src/Main.cpp` only.
  * `gc_tests` (Catch2 v3 `Catch2WithMain`): links `gc_ui` (headless component tests need a
    `ScopedJuceInitialiser_GUI`; Linux CI runs them under `xvfb-run`).
  * `gc_test_plugin` (`juce_add_plugin`, FORMATS VST3, tests only): a gain plug-in
    used to test VST3 hosting on every OS.
* Options: `GC_BUILD_TESTS` (ON), `GC_EMBED_WORKER` (OFF), `GC_DEBUG_AUTOMATION` (ON for
  Debug, OFF for Release), `GC_DEV_WORKER_PYTHON` (path written to a sidecar file
  `worker-python.txt` next to the executable in development builds only, the equivalent
  of the `GCWorkerPython` Info.plist key; release binaries never contain a build path).
* `FETCHCONTENT_BASE_DIR` = `build/juce/_deps` (shared by presets, cached in CI).

### 1.3 Third-party dependencies

| Dependency | Version (pin) | Licence | How fetched | Use |
|---|---|---|---|---|
| JUCE | tag `8.0.18-security` (latest 8.x tag on GitHub, 2026-12-19; JUCE 9.0.7 exists but the owner fixed JUCE 8) | AGPLv3 (chosen) | FetchContent GIT_TAG + recorded commit SHA | GUI, audio I/O, file formats, DSP utilities, plug-in hosting |
| Catch2 | v3.16.1 | BSL-1.0 | FetchContent | tests only |
| Signalsmith Stretch | 1.4.0 (verified: CMake INTERFACE target `signalsmith-stretch`; API `presetDefault`, `reset`, `seek`, `outputSeek`, `process`, `flush`, `exact`, `inputLatency`, `outputLatency`, `setTransposeSemitones`) | MIT | FetchContent | speed/pitch after the submix, offline export, take rendering |
| signalsmith-linear | 0.6.4 (fetched by Stretch's own CMake) | MIT | transitive FetchContent | Stretch's FFT/STFT. Configure `SIGNALSMITH_USE_PFFFT=ON`, `SIGNALSMITH_USE_ACCELERATE=OFF` so one FFT runs on every OS |
| pffft (marton78) | v1.3.2 | BSD-like (FFTPACK) | FetchContent | analysis FFT (and Stretch via linear) |
| SQLite amalgamation | 3.55.0 (`sqlite-amalgamation-3550000.zip`, current on sqlite.org) | public domain | FetchContent URL + `URL_HASH SHA3_256=` | library database |
| nlohmann/json | v3.12.0 | MIT | FetchContent | Song documents, settings, worker protocol, LRCLIB, yt-dlp JSON |
| reproc / reproc++ | v14.2.7 (verified: `REPROC_ENV_EMPTY` + extra env; Windows uses `CreateProcessW` with UTF-8→UTF-16 conversion) | MIT | FetchContent | worker, yt-dlp, FFmpeg child processes with stdin/stdout pipes |
| TagLib | v2.3.2 | LGPL-2.1 / MPL-1.1 | FetchContent (static) | title/artist/album/artwork from MP3/M4A/FLAC/WAV/AIFF |
| utf8proc | v2.12.0 (pinned in WP0) | MIT | FetchContent | case and diacritic folding for search, artist grouping and natural sort |

Choices:

* **FFT: pffft, not `juce::dsp::FFT`.** `juce::dsp::FFT` picks a different engine
  on each platform: vDSP on Apple, IPP or FFTW when enabled, a simple fallback
  otherwise. The analysis would then differ between OSes, and the fallback is
  slow. pffft gives the same SIMD code on all three OSes. The real FFT needs
  N to be a multiple of 32. All analysis frames are powers of two of 512 or
  more (TempoEstimator 512/1024; Chromagram `1 << round(log2(sr·0.186))`).
  **Scaling:** `vDSP_fft_zrip` returns twice the mathematical DFT. SpectralFrames then
  divides by the frame size. The thresholds (`log1p(1000·mag)`, silence ratios) were tuned
  on those values, so the port must multiply pffft magnitudes by 2/N to match. Bin 0 keeps
  DC only, as in Swift.
* **Child processes: reproc++.** `juce::ChildProcess` cannot write stdin. reproc
  supports argv arrays, an empty environment plus explicit variables, stdin
  write/close and non-blocking reads on all three OSes. On Windows, an argv array
  must become one command line for `CreateProcessW`. reproc quotes it itself and
  no `cmd.exe` is involved. That is acceptable under the "no shell" rule. The
  fallback is our own `ChildProcess` (posix_spawn + pipes / CreateProcessW). It
  hides behind the same interface, so it can be swapped without touching callers.
* **Decoding per OS:**

  | Format | macOS | Windows | Linux |
  |---|---|---|---|
  | WAV, AIFF, FLAC | JUCE built-in | JUCE built-in | JUCE built-in |
  | MP3 | JUCE `MP3AudioFormat` (same decoder on all OSes) | same | same |
  | M4A/AAC (ADTS) | JUCE `CoreAudioFormat` | JUCE `WindowsMediaAudioFormat` **(unverified for .m4a/.aac; WP4)** | FFmpeg fallback: user-installed `ffmpeg` found only in fixed directories, run with argv, decodes to a temp WAV; without FFmpeg the import fails with a clear message |

  The managed copy keeps the original bytes (`source.<ext>`) whatever decoder validated it.
  The worker decodes the source itself: mlx_audio_io for MLX, and for torch
  (**unverified**, WP11b) python-audio-separator's loader (librosa/soundfile; M4A may need
  FFmpeg or PyAV).
* **Encoding:** WAV 24-bit and float via `WavAudioFormat`, FLAC 24-bit via `FlacAudioFormat`,
  MP3 via external FFmpeg (unchanged decision 18).
* **Not used:** juce::JSON (nlohmann gives typed access and float control), JUCE's ChildProcess,
  FFmpeg libraries (size, licence surface).

---

## 2. Module-by-module mapping

Platform replacements used throughout: `AVAudioFile` → `juce::AudioFormatReader/Writer`
via `gc::audio::AudioFileIO`; `Accelerate/vDSP` → plain C++ loops (+ pffft);
`FileManager` → `juce::File`; `Process` → `gc::process::ChildProcess`; Swift
`actor`/`Task` → a `juce::ThreadPool` + `std::function` callbacks marshalled to the
message thread by `AppController`; `UserDefaults` → `gc::persist::SettingsStore`.

### 2.1 Core (`Sources/GuitarCompanionCore`)

| Swift file → types | C++ (app/core) | Platform API replacement | Swift tests that specify it |
|---|---|---|---|
| Domain/Song.swift → `SeparationRecord`, `Song` | `domain/Song.h` (`gc::Song`, `gc::SeparationRecord`) + `persist/SongCodec.cpp` | Codable → nlohmann with explicit required/optional keys (§4) | LibraryStoreTests, TakeTests (persist), SavedMixTests (persist), StudioExperienceTests |
| Domain/SongInfo.swift → `SongInfoError`, `Song.withInfo`, `WebMetadata` | `domain/SongInfo.h/.cpp` | `JSONSerialization` → nlohmann | SongInfoTests |
| Domain/StemKind.swift → `StemKind`, `SeparationMode`, `QualityTier` | `domain/StemKind.h` (enums + `toString/fromString`, order) | – | MixerStateTests, ModelSelectionTests |
| Domain/MixerState.swift → `ChannelState`, `MixerState` | `domain/MixerState.h/.cpp` | – | MixerStateTests, StudioExperienceTests (order) |
| Domain/PracticeData.swift → `SavedLoop`, `PracticeSettings`, `SavedMix`, `MixerState.applying/isolating`, `Song.next*Name` | `domain/PracticeData.h/.cpp` | – | PracticeDataTests, SavedMixTests |
| Domain/LoopRegion.swift → `LoopRegion`, `Edge` | `domain/LoopRegion.h` (`std::optional` factory) | – | PracticeTransportTests (invalid loops), PracticeExperienceTests |
| Domain/Take.swift → `Take` | `domain/Take.h` | – | TakeTests |
| Domain/PracticeStats.swift → `PracticeSession`, `PracticeTracker`, `PracticeStats`, `PracticeDuration` | `domain/PracticeStats.h/.cpp` | `Calendar.current` → explicit `gc::Calendar` (local time zone, first weekday from OS locale: `CFLocale` on macOS, `GetLocaleInfoEx(LOCALE_IFIRSTDAYOFWEEK)` on Windows, `nl_langinfo(_NL_TIME_FIRST_WEEKDAY)` on glibc; tests inject the calendar) | PracticeStatsTests, StudioExperienceTests |
| Domain/PracticeSessionState.swift → `PlaybackBookmark`, `RecordingBlock` | `domain/PracticeSessionState.h` | – | PracticeExperienceTests |
| Domain/PracticePreset.swift → `PracticePreset` | `domain/PracticePreset.h/.cpp` | – | PracticePresetTests, PracticeExperienceTests |
| Domain/ModelSelection.swift → `ModelSelection`, `PracticeGoal` | `domain/ModelSelection.h/.cpp` | – | ModelSelectionTests, PracticeExperienceTests |
| Domain/Lyrics.swift → `Lyrics`, `Word`, `Line` | `analysis/Lyrics.h/.cpp` | Swift Regex → hand-written LRC tokenizer (no `std::regex` on hot path) | LyricsTests |
| Domain/Transcription.swift → `TranscribedWord`, `TranscriptionError`, `Lyrics.transcribed` | `analysis/Transcription.h/.cpp` | `String(format:)` → `std::snprintf` | TranscriptionTests |
| Library/LibraryStore.swift → `LibraryStoreError`, `LibraryStore` | `library/LibraryStore.h/.cpp` | system SQLite3 → amalgamation; `NSLock` → `std::mutex`; same SQL, bound parameters | LibraryStoreTests |
| Library/LibraryManager.swift → `LibraryManager` | `library/LibraryManager.h/.cpp` | `FileManager` → `juce::File`; escape check on normalised paths (rejects `..`, absolute, drive letters, backslashes, symlinks that leave the song folder) | LibraryManagerTests, PracticeExperienceTests (backup) |
| Library/LibraryQuery.swift → `LibrarySection`, `LibrarySort`, `LibraryQuery`, `TimeFormatting` | `library/LibraryQuery.h/.cpp` | `.caseInsensitive/.diacriticInsensitive` and `localizedStandardCompare` → utf8proc fold + natural (digit-aware) compare **(ordering may differ slightly from Foundation; see §6)** | LibraryQueryTests, PracticeExperienceTests |
| Library/SeparationService.swift → `SeparationService` | `worker/SeparationService.h/.cpp` | Task cancellation → `CancelToken` + `WorkerClient::cancel` | SeparationServiceTests |
| Support/AppPaths.swift → `AppPaths` | `library/AppPaths.h/.cpp` | `applicationSupportDirectory` → per-OS root (§4.6) | LibraryStoreTests (layout) |
| Support/AppearanceSettings.swift → `AppearanceSettings` | `persist/AppearanceSettings.h/.cpp` (model) + LookAndFeel switch in gui | `UserDefaults` → `SettingsStore`; `NSAppearance` → `gc::gui::Theme::apply(Mode)` (system = `Desktop::isDarkModeActive()`) | AppearanceSettingsTests |
| Support/LanguageSettings.swift → `LanguageSettings` | `persist/LanguageSettings.h/.cpp` + `support/Localization.h` (`gc::tr`) | `Bundle`/lproj → `juce::LocalisedStrings` per language; automatic = OS UI language (`SystemStats::getDisplayLanguage()`) | AppLanguageTests |
| Support/ToolLocator.swift → `ToolLocator` | `process/ToolLocator.h/.cpp` | fixed per-OS directories only (§3 #18, #27) | ExportOptionsTests (`toolLocatorSearchesOnlyTheGivenDirectories`) |
| Worker/WorkerProtocol.swift → `WorkerRequest`, `WorkerInfo`, `SeparationModel`, `SeparationStage`, `WorkerEvent`, `LineBuffer` | `worker/WorkerProtocol.h/.cpp` | `JSONSerialization` (sorted keys, unescaped slashes) → nlohmann (std::map keeps sorted keys; `dump()` does not escape `/`) | WorkerProtocolTests |
| Worker/WorkerClient.swift → `WorkerLaunch`, `SeparationUpdate`, `WorkerClientError`, `SeparationJob`, `WorkerClient` | `worker/WorkerClient.h/.cpp` | `Process`+`Pipe` → reproc++; actor → mutex + reader thread; `AsyncThrowingStream` → `JobHandle` with callbacks; `SIGPIPE` ignore on POSIX | WorkerClientTests (reuses `Fixtures/stub_worker.py`) |
| Worker/WorkerLocator.swift → `WorkerLocator` | `worker/WorkerLocator.h/.cpp` | Info.plist key → sidecar file; embedded path per OS (§4.6); minimal env per OS (§3 #17) | WorkerLocatorTests |
| Import/AudioImporter.swift → `ImportError`, `AudioImporter` | `import/AudioImporter.h/.cpp` | `AVAudioFile` validation → `AudioDecoders::openReader`; `AVURLAsset.commonMetadata` → TagLib (`MetadataReader`) | AudioImporterTests |
| Import/AudioSniffer.swift → `AudioContainer`, `AudioSniffer` | `import/AudioSniffer.h/.cpp` | – | AudioSnifferTests |
| Import/Artwork.swift → `ArtworkError`, `Artwork` | `import/Artwork.h/.cpp` | CGImage/ImageIO → `juce::ImageFileFormat::loadFrom`, `Image::rescaled(…, highResamplingQuality)`, `JPEGImageFormat::setQuality(0.9)` | ArtworkTests |
| Import/LyricsSearch.swift → `LyricsSearch`, `Match`, `Failure` | `import/LyricsSearch.h/.cpp` | `URLSession` → `juce::URL::createInputStream` (HTTPS; curl on Linux, WinINet on Windows); same User-Agent, query encoding (`+` → `%2B`), 15 s timeout, throttle/429 rules | LyricsTests (matching/ranking parts) |
| Import/URLDownloader.swift → `URLDownloadError`, `URLDownloader`, `Download` | `import/URLDownloader.h/.cpp` | `Process` → ChildProcess; identical argv list; env `PATH` (per OS), `HOME` (+`USERPROFILE` on Windows) = work dir, `LANG=en_US.UTF-8` | URLDownloaderTests (stand-in executable, written as a Python script on all OSes) |
| Audio/MultitrackPlayer.swift → `PlayerError`, `MultitrackPlayer` | `audio/PlaybackEngine.h/.cpp` (+ `audio/Lane.h`, `audio/LoopCrossfade.cpp`) | AVAudioEngine graph → one `render(AudioBuffer&, numSamples)` that reads every lane from one frame counter → submix → `Stretcher` → `Limiter`; AVAudioUnitPeakLimiter → `gc::audio::Limiter` (look-ahead peak limiter, own code) | MultitrackPlayerTests, PracticeTransportTests, RealtimeClockTests, MetronomeTests (player parts), TakeTests (`playsATakeInTimeWithTheSong`, `mutedTakeIsSilent`, `rejectsATakeOfTheWrongLength`, `mapsClockTimeToSongTime`, `reportsLooping`) |
| Audio/ClickTrack.swift → `CountIn`, `ClickTrack` | `audio/ClickTrack.h/.cpp`, `analysis/CountIn.h/.cpp` | – | MetronomeTests |
| Audio/StemMeter.swift → `StemMeter` | `audio/StemMeter.h` (atomic peak, lock-free) | tap → measured inside the render callback | StudioExperienceTests (`meterReadsBothChannelsAndAppliesFader`) |
| Audio/VocalLeveler.swift → `VocalLeveler` | `audio/VocalLeveler.h/.cpp` | vDSP → loops | VocalLevelerTests, LibraryManagerTests (leveled vocals) |
| Audio/BackingStabilizer.swift → `BackingStabilizer` | `audio/BackingStabilizer.h/.cpp` | vDSP → loops; atomic folder publish via rename | BackingStabilizerTests |
| Audio/Waveform.swift → `Waveform` | `audio/Waveform.h/.cpp` | – | PracticeDataTests.swift (`WaveformTests` suite) |
| Analysis/AudioAnalyzer.swift → `AudioAnalyzer` | `analysis/AudioAnalyzer.h/.cpp` | `vDSP_vsma` → loop | SongAnalysisTests, AnalysisTests |
| Analysis/SpectralFrames.swift → `SpectralFrames` | `analysis/SpectralFrames.h/.cpp` | vDSP FFT → pffft (×2/N scaling, see §1.3); Hann "denormalized" window = `0.5·(1−cos(2πn/N))`, n=0…N−1 | AnalysisTests |
| Analysis/TempoEstimator.swift → `TempoEstimate`, `TempoEstimator` | `analysis/TempoEstimator.h/.cpp` | `vDSP_dotpr` → loop | AnalysisTests, AdaptiveBeatTests |
| Analysis/BeatTracker.swift → `BeatTracker` | `analysis/BeatTracker.h/.cpp` | – | AdaptiveBeatTests |
| Analysis/BeatMap.swift → `BeatMap` | `analysis/BeatMap.h/.cpp` | – | SongAnalysisTests, MetronomeTests |
| Analysis/KeyEstimator.swift → `Chromagram`, `KeyEstimate`, `KeyEstimator` | `analysis/Chromagram.h/.cpp`, `analysis/KeyEstimator.h/.cpp` | – | AnalysisTests |
| Analysis/ChordEstimator.swift → `ChordEstimator` | `analysis/ChordEstimator.h/.cpp` | – | AnalysisTests, ChordAccuracyTests, ExtendedChordTests |
| Analysis/MeterEstimator.swift → `MeterEstimator` | `analysis/MeterEstimator.h/.cpp` | `vDSP.rootMeanSquare/mean` → loops | MeterTests |
| Analysis/Meter.swift → `Meter`, `MeterEstimate` | `analysis/Meter.h/.cpp` | – | MeterTests |
| Analysis/MusicTheory.swift → `PitchNames`, `MusicalKey`, `Chord`, `Chord.Quality`, `ChordSegment`, `Chord.secondaryName(in:)` | `analysis/MusicTheory.h/.cpp` | `Locale` → language code string | ExtendedChordTests, AppLanguageTests (Greek names) |
| Analysis/SongAnalysis.swift → `SongAnalysis` (+ `practiceBPM`, `nextChord`, `ChordSegment.isUncertain`) | `analysis/SongAnalysis.h` (data, WP1) + `analysis/SongAnalysisLogic.cpp` (WP6b) | `String(format:"%.4f…")` + FNV-1a → identical byte-level algorithm (click file names must match) | SongAnalysisTests, MeterTests, MetronomeTests, PracticeExperienceTests |
| Analysis/ChordGuide.swift → `ChordGuide`, `Entry` | `analysis/ChordGuide.h/.cpp` | `Double.nextDown` → `std::nextafter` | ChordGuideTests |
| Analysis/GuitarShape.swift → `GuitarShape`, `Chord.guitarShape` | `analysis/GuitarShape.h/.cpp` | – | ChordGuideTests, ExtendedChordTests |
| Analysis/MetronomeBeat.swift → `MetronomeBeat` | `analysis/MetronomeBeat.h/.cpp` | – | MetronomeTests |
| Analysis/TapTempo.swift → `TapTempo` | `analysis/TapTempo.h` | – | SongAnalysisTests (tap tests) |
| Export/ExportSelection.swift → `ExportSelection` | `export/ExportSelection.h/.cpp` | – | SavedMixTests (`ExportSelectionTests`) |
| Export/MixdownExporter.swift → `ExportFormat`, `ExportError`, `ExportReport`, `MixdownExporter` | `export/MixdownExporter.h/.cpp` | AVAudioFile settings → `WavAudioFormat` (24-bit int / 32-bit float), `FlacAudioFormat` (24-bit); `.caf` scratch → float WAV; FFmpeg argv unchanged | MixdownExporterTests, ExportOptionsTests |
| Export/TimePitchRenderer.swift → `TimePitchRenderer`, `MultitrackPlayerLimits` | `export/TimePitchRenderer.h/.cpp`, `audio/Stretcher.h/.cpp` | AVAudioUnitTimePitch offline → Signalsmith `seek`/`process`/`flush` with latency compensation; rate range 0.25…4 offline, 0.5…1.5 player; pitch ±24 offline, ±12 player | ExportOptionsTests, TakeTests |
| Studio/RigSettings.swift → `PluginReference`, `RigSettings` | `studio/RigSettings.h/.cpp` | `AudioComponentDescription` → `PluginReference {format, identifier}` plus the legacy AU triple (§4.7) | GuitarRigTests (`RigSettingsTests`), StudioExperienceTests |
| Studio/GuitarRig.swift → `RigError`, `PluginInfo`, `GuitarRig` | `studio/RigChain.h/.cpp` (built-in DSP, core) + `hosting/PluginSlot.h/.cpp` + `hosting/AudioHost.h/.cpp` | AVAudioUnitEQ → `juce::dsp::IIR` low shelf 100 Hz / peak 800 Hz (1.5 oct → Q≈0.92) / high shelf 3.2 kHz; AVAudioUnitDistortion `.multiDistortedCubed` → own cubic waveshaper with pre-gain −12…+12 dB and wet/dry `min(1, 0.4+drive)`; AVAudioUnitDelay → `juce::dsp::DelayLine` + 6 kHz one-pole low-pass; AVAudioUnitReverb `.mediumRoom` → `juce::dsp::Reverb` with a fixed "medium room" parameter set; offline input hook kept for tests. **The sound will differ from Apple's units; tests are behavioural.** | GuitarRigTests |
| Studio/AudioDevices.swift → `AudioDevice`, `AudioDevices` | `hosting/DeviceList.h/.cpp` | Core Audio property queries → `AudioIODeviceType::scanForDevices/getDeviceNames(true)`, channel names from the opened device; identifier = `<type name>/<device name>` | AudioDevicesTests (guarded: skips when no input device, as on CI) |
| Studio/GuitarInputSession.swift → `GuitarInputSession` | `studio/InputSession.h/.cpp` | async prepare → callback + generation token | GuitarInputSessionTests |
| Studio/PitchDetector.swift → `DetectedPitch`, `PitchDetector`, `TunerReading`, `TunerStream` | `studio/PitchDetector.h/.cpp` | – | TunerTests |
| Studio/Takes.swift → `TakeError`, `RawTake`, `TakeRecorder`, `TakeRenderer` | `studio/TakeRecorder.h/.cpp`, `studio/TakeRenderer.h/.cpp` | host time → capture sample counter (§3 #21/#22); `AVAudioConverter` max quality → `juce::WindowedSincInterpolator` per channel; lock-free FIFO + writer thread instead of writing on the audio thread | TakeTests |
| GuitarCompanionCore.swift (version constant) | `core/include/gc/Version.h` (generated by CMake) | – | – |

Several Swift test files hold more than one suite. Each suite is ported to the WP that owns
its subject: AnalysisTests.swift (`MusicTheoryTests` → WP1; `TempoEstimatorTests`,
`KeyEstimatorTests`, `ChordEstimatorTests`, `AnalysisSourceTests` → WP6a), GuitarRigTests.swift
(`RigSettingsTests` → WP1), LibraryQueryTests.swift (`TimeFormattingTests` → WP2),
LibraryStoreTests.swift (`AppPathsTests` → WP1), MetronomeTests.swift (`ClickTrackTests`,
`MetronomePlaybackTests` → WP5b), PracticeDataTests.swift (`WaveformTests` → WP7),
PracticeStatsTests.swift (`PracticeTrackerTests` → WP1, `PracticeSessionStoreTests` → WP2),
SavedMixTests.swift (`ExportSelectionTests` → WP7), SongAnalysisTests.swift (`TapTempoTests` →
WP6b, `AudioAnalyzerFileTests` → WP6a), SongInfoTests.swift (`WebMetadataTests` → WP1),
TakeTests.swift (`SongTakesTests` → WP1, `TakeRendererTests`/`TakeRecorderTests` → WP8,
`TakePlaybackTests` → WP5b), TunerTests.swift (`PitchDetectorTests`, `TunerNoteTests`,
`TunerStreamTests` → WP8), WorkerProtocolTests.swift (`LineBufferTests` → WP3).

### 2.2 App shell (`Sources/GuitarCompanion`)

| Swift file → types | C++ | Notes / tests |
|---|---|---|
| App/AppModel.swift (+Analysis, +URLImport, +VocalLeveling) → `AppModel`, `WorkerStatus`, `Job`, `SidebarItem`, `AlertContent`, `PracticeDisplay` | `core/app/AppController.h/.cpp` (+ `AppControllerAnalysis.cpp`, `AppControllerImport.cpp`, `AppControllerMix.cpp`) | Non-GUI so it can be tested; owns services, debounced saves (400 ms), selection, job state; notifies listeners via `juce::ChangeBroadcaster`-style listener list on the message thread. New `AppControllerTests` cover the flows the Swift app tests only through DebugAutomation (import → separate with stub worker → load → analysis → metronome). |
| App/StudioModel.swift → `StudioModel`, `TunerAnalyser` | `core/app/StudioController.h/.cpp` (+ `hosting` glue) | Tuner, input session, recording, plug-in, stats. |
| App/GuitarCompanionApp.swift → `GuitarCompanionApp`, `PlaybackShortcuts`, `AppCommands` | `gui/GuitarCompanionApplication.cpp`, `gui/MainWindow.cpp`, `gui/CommandRegistry.cpp` | `juce::ApplicationCommandManager` + `KeyPressMappingSet`; Cmd on macOS = Ctrl elsewhere (`ModifierKeys::commandModifier`); keys go to playback unless a `TextEditor` has focus; Space auto-repeat ignored; macOS menu bar via `MenuBarModel::setMacMainMenu`, in-window menu bar on Windows/Linux. PlaybackShortcutTests → `CommandRegistryTests` (headless). |
| App/DebugAutomation.swift → `DebugAutomation` | `gui/DebugAutomation.cpp` (only with `GC_DEBUG_AUTOMATION`) | Same walkthrough and snapshot names; `Component::createComponentSnapshot` → PNG (§5, WP19). |
| Views/RootView.swift → `RootView`, `SidebarView`, `WorkerStatusView`, `SongListView`, `SongRow`, `EmptyLibraryView` | `gui/library/{RootComponent,Sidebar,WorkerStatusBadge,SongList,SongRow,EmptyLibrary}.cpp` | `SongList` on `juce::ListBox`; drag & drop via `FileDragAndDropTarget`. |
| Views/SongDetailView.swift → `SongDetailView`, `ExportMenu`, `SeparationSetupView`, `SeparationProgressView`, `SongInfoSheet` | `gui/detail/{SongDetail,ExportMenu,SeparationSetup,SeparationProgress,SongInfoDialog}.cpp` | Sheets → `DialogWindow` / overlay; save/open panels → `juce::FileChooser` (async). |
| Views/PracticeView.swift → `PracticeView`, `QuickMixBar`, `WaveformView`, `ChordLaneView`, `TempoKeyBar`, `MetronomeLights`, `LoopControls`, `SpeedControl`, `PitchControl`, `SavedLoopsView` | `gui/practice/*.cpp` (one file each) | 30 Hz `Timer` polls engine position (atomics). |
| Views/MixerView.swift → `MixerView`, `ChannelStrip`, `ChannelButton`, `TransportBar`, `SettingsView` | `gui/mixer/{Mixer,ChannelStrip,ChannelButton,TransportBar}.cpp`, `gui/settings/SettingsComponent.cpp` | Settings window adds the worker backend/device choice. |
| Views/ChordGuideView.swift → `ChordGuideView`, `ChangeTarget`, `FretDiagram` | `gui/practice/{ChordGuide,FretDiagram}.cpp` | |
| Views/LyricsView.swift → `PracticeDisplayView`, `LyricsReader`, `WordFlow` | `gui/lyrics/{PracticeDisplay,LyricsReader,WordFlowLayout}.cpp` | |
| Views/LyricsEditor.swift → `LyricsEditor` | `gui/lyrics/LyricsEditor.cpp` | LRC/TXT import, LRCLIB search, transcription. |
| Views/StudioViews.swift → `GuitarPanel`, `LevelMeter`, `TunerView`, `CentsGauge`, `TakesView`, `RecordButton`, `StatisticsView`, `WebImportSheet` | `gui/studio/*.cpp`, `gui/library/{Statistics,WebImportDialog}.cpp` | Plug-in editor in its own `DocumentWindow` (`AudioProcessor::createEditorIfNeeded`). |
| Views/Theme.swift → `Theme`, `ArtworkView`, display-name extensions | `gui/Theme.h/.cpp`, `gui/GcLookAndFeel.cpp`, `gui/ArtworkComponent.cpp`, `gui/DisplayNames.cpp` | Colours copied from Theme.swift, light/dark palettes. |
| Resources/{en,el}.lproj/Localizable.strings | `app/resources/i18n/el.txt` (+ identity English) | 378-line Greek file converted by `scripts/convert-strings.py`; `%@`, `%d`, `%lld` → positional `gc::tr(key, args…)`. |

### 2.3 Worker (`worker/gc_worker`)

| Module | Change | pytest |
|---|---|---|
| `__main__.py` | add `--backend {auto,mlx,torch}` and `--device {auto,cpu,cuda}`; build backend through `backends.select()`; **move the `import mlx_audio_separator` probe out of `__main__` into `mlx_backend.probe()`** (today `__main__` imports it, which conflicts with the AGENTS rule) | test_server (new main/arg tests) |
| `server.py` | `hello` adds `backend`, `device`, `devices`; keeps `mlx_device`; `transcription` = backend capability (false on torch) | test_server |
| `engine.py` | unchanged contract; `Backend` protocol gains `name`, `device`, `capabilities` | test_engine |
| `catalog.py` | catalog per backend: `CATALOGS = {"mlx": …, "torch": …}`; same public ids where the stems are identical (so `SeparationRecord.modelID` stays meaningful); `requires_conversion` only for MLX | test_catalog |
| `mlx_backend.py` | unchanged behaviour; only module importing `mlx_audio_separator` | test_mlx_backend, test_integration_mlx |
| `torch_backend.py` (new) | only module importing `audio_separator` (python-audio-separator) and, at module level, `torch`; same `load/unload/separate/decode_mix`; tqdm-patch cancellation; `normalization_threshold=1.0`; CUDA cache freed on unload | test_torch_backend (fakes), test_integration_torch (`-m integration_torch`, CPU) |
| `transcription.py` | stays MLX-only (imports `mlx_audio`); imported lazily only when the backend reports the capability | test_transcription |
| `studio.py`, `stem_mix.py`, `progress.py`, `protocol.py` | backend-independent, unchanged | existing tests |
| `pyproject.toml` | `mlx-audio*` deps under marker `sys_platform == 'darwin' and platform_machine == 'arm64'`; extras `torch-cpu` and `torch-cuda` (CUDA wheels from the PyTorch index via `[tool.uv.sources]`/`[[tool.uv.index]]`, declared as conflicting extras) **(unverified: uv resolution of both extras in one universal lock; WP11b)** | – |

---

## 3. The 31 ARCHITECTURE decisions, re-evaluated

| # | Verdict | JUCE port |
|---|---|---|
| 1 SwiftPM, no Xcode project | **Adapt** | CMake + Ninja + CLT clang; `juce_add_gui_app` builds the `.app`; `scripts/build-juce-app.sh` assembles packages. No Xcode anywhere. |
| 2 SQLite + one JSON document per song | **Keep** | SQLite amalgamation (pinned), byte-identical schema (§4.1), bound parameters only. |
| 3 Python worker child process, JSON Lines | **Keep** | Same protocol v1 with *additive* fields; launch flags `--backend/--device` (absent ⇒ `auto` ⇒ MLX on Apple Silicon, so the Swift app is unaffected); reproc++ pipes. |
| 4 Curated model catalog in the worker | **Keep, extend** | One catalog per backend; the app still shows only what `list_models` reports. |
| 5 One model resident at a time | **Keep** | Also `torch.cuda.empty_cache()` on unload. |
| 6 Cooperative cancellation via tqdm | **Keep** | Same patching for audio-separator's loops **(unverified which modules iterate tqdm; WP11b)**; process kill stays the fallback. |
| 7 `normalization_threshold = 1.0` | **Keep** | Passed to both separators **(audio-separator parameter name unverified; WP11b)**. |
| 8 Managed copy, relative paths, escape check | **Keep** | Cross-platform normalisation; also rejects `\`, drive-letter and UNC components. |
| 9 Transport never pauses nodes individually | **Adapt** | There are no nodes: a single render callback reads every lane at one shared frame index, so alignment holds by construction. The phase-cancelling tests stay. |
| 10 Container sniffing before decode | **Keep** | Same signatures; JUCE's MP3 reader is also permissive. |
| 11 Static export gain, no limiter | **Keep** | Two-pass peak → single gain to 0.98. |
| 12 BS-RoFormer SW converted once (MLX) | **Keep (MLX only)** | The torch backend loads the `.ckpt` directly; no conversion, `requires_conversion=false`. |
| 13 One time-pitch unit after the submix | **Keep** | One Signalsmith `Stretch` instance after the submix. The playhead counts input frames the stretcher consumed. The audible frame subtracts `(stretch.outputLatency()·rate + stretch.inputLatency())` plus device output latency × rate **(exact formula fixed in WP5b by test)**. `reset()` + `seek()` (pre-roll) on every start/seek. |
| 14 Loops are scheduled, not seeked | **Adapt** | The read index wraps from B to A inside the callback. The 15 ms equal-power tail (from `makeLoopTails`) is precomputed per lane when the loop is set. No look-ahead scheduling is needed. |
| 15 Failed downloads leave nothing | **Keep** | Engine-level, both backends. |
| 16 Playhead uses the host clock | **Drop/replace** | The position advances only through rendered frames. When the device restarts (`audioDeviceStopped`/`AboutToStart`), the engine keeps its frame index and resumes there. RealtimeClockTests becomes "device restart resumes from the same frame". |
| 17 Worker `HOME` = `WorkerHome/` | **Keep, extend** | Windows also sets `USERPROFILE`, `APPDATA`, `LOCALAPPDATA` → WorkerHome and passes `SYSTEMROOT`/`WINDIR` (Python and CUDA DLL loading need them). Every OS sets `HF_HUB_DISABLE_TELEMETRY=1`, `DO_NOT_TRACK=1`, `PYTHONUNBUFFERED=1` and `TORCH_HOME=<Models>/torch`. PATH is fixed per OS (§4.6). |
| 18 MP3 via optional FFmpeg | **Keep** | ToolLocator fixed dirs: macOS `/opt/homebrew/bin`, `/usr/local/bin`, `/usr/bin`; Linux `/usr/bin`, `/usr/local/bin`, `/snap/bin`; Windows `%LOCALAPPDATA%\Microsoft\WinGet\Links`, `%ProgramData%\chocolatey\bin`, `%USERPROFILE%\scoop\shims`, `%ProgramFiles%\ffmpeg\bin`. Never `PATH`. |
| 19 Music analysis in the app, not the worker | **Keep** | C++ with pffft; same algorithms and constants. |
| 20 Metronome = click-track file scheduled like a stem | **Keep** | Click lane in PlaybackEngine; same `click-<fnv>.wav` name so caches are shared. |
| 21 Guitar rig on its own AVAudioEngine | **Re-decide** | One `juce::AudioDeviceManager` and one callback that renders player + rig. JUCE can open different input and output devices; on macOS it combines them internally. With no input device the input channel count is 0 and the player still works. Take alignment uses the shared sample counter instead of host time. **Risk: clock drift with two physical devices (§6).** |
| 22 Takes are song-length files played as lanes | **Keep** | Same formula, in samples: first captured sample's song time = song time at record start + (captureSample − inputLatency − outputLatency − userCorrection − startSample)/sr × rate. Any transport change ends the take. |
| 23 No recording while looping | **Keep** | `RecordingBlock` unchanged. |
| 24 Practice time counts playing time only | **Keep** | Same `practice_sessions` table and thresholds (10 s, 30 min). |
| 25 Embedded runtime = uv python-build-standalone + locked wheels | **Keep (all OSes)** | `scripts/bundle-worker.py`: macOS `Contents/Resources/worker/python/bin/python3`, Windows `<install>\worker\python\python.exe`, Linux AppImage `usr/lib/guitar-companion/worker/python/bin/python3`; `uv export --locked --require-hashes`. |
| 26 RECORD hashes refreshed for re-signed Mach-O only | **Keep (macOS only)** | Ad-hoc signing still re-signs Mach-O files; Windows/Linux are unsigned and need no refresh. |
| 27 Web import via user-installed yt-dlp | **Keep** | Same argv, same confirmation; per-OS fixed dirs as #18. |
| 28 Vocals max = SW summed to two stems | **Keep** | In both backend catalogs if SW is available for torch **(unverified)**. |
| 29 All jobs on one worker thread | **Keep** | Required for MLX; harmless for torch. |
| 30 Vocal leveling renders an offline copy | **Keep** | Same file `vocals.leveled.wav`. |
| 31 Opt-in Studio Quality | **Keep (MLX); torch if all components exist** | The catalog lists `studio-*` for torch only when SW, Kim, HT-Demucs FT and Becruily all load in audio-separator **(unverified; WP11b)**. |

Toolchain notes (SwiftPM #10557, `@State` macro): **drop** for the JUCE app.

---

## 4. Persistence contract (must stay byte-compatible with the Swift app)

### 4.1 SQLite (`<root>/library.sqlite`)

Opened with `SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX`, then
executed verbatim (from `LibraryStore.init`):

```sql
PRAGMA journal_mode=WAL;
CREATE TABLE IF NOT EXISTS songs (
    id TEXT PRIMARY KEY,
    title TEXT NOT NULL,
    artist TEXT NOT NULL,
    date_imported REAL NOT NULL,
    last_practiced REAL,
    favorite INTEGER NOT NULL DEFAULT 0,
    document BLOB NOT NULL
);
CREATE TABLE IF NOT EXISTS practice_sessions (
    id TEXT PRIMARY KEY,
    song_id TEXT,
    start REAL NOT NULL,
    seconds REAL NOT NULL
);
CREATE INDEX IF NOT EXISTS practice_sessions_start ON practice_sessions(start);
```

Statements (verbatim, bound parameters):

```sql
INSERT INTO songs (id, title, artist, date_imported, last_practiced, favorite, document)
VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7)
ON CONFLICT(id) DO UPDATE SET title=?2, artist=?3, date_imported=?4,
    last_practiced=?5, favorite=?6, document=?7;
SELECT document FROM songs ORDER BY date_imported DESC;
DELETE FROM songs WHERE id = ?1;
INSERT OR REPLACE INTO practice_sessions (id, song_id, start, seconds) VALUES (?1, ?2, ?3, ?4);
SELECT id, song_id, start, seconds FROM practice_sessions WHERE start >= ?1 ORDER BY start;
```

Column encodings (pay attention to the **two different epochs**):

| Column | Value |
|---|---|
| `songs.id` | `UUID.uuidString`: **upper-case** `8-4-4-4-12` |
| `songs.title`, `artist` | text, same as the document |
| `songs.date_imported` | **Unix seconds** (`timeIntervalSince1970`) |
| `songs.last_practiced` | Unix seconds or NULL |
| `songs.favorite` | 0/1 |
| `songs.document` | BLOB = UTF-8 JSON of `Song` (§4.2) |
| `practice_sessions.id` | upper-case UUID |
| `practice_sessions.song_id` | upper-case UUID or NULL |
| `practice_sessions.start` | **seconds since 2001-01-01T00:00:00Z** (`timeIntervalSinceReferenceDate`; Unix = value + 978307200) |
| `practice_sessions.seconds` | double |
| `sessions(since: nil)` | binds `-Double.greatestFiniteMagnitude` (`-1.7976931348623157e308`) |

Rows whose document fails to decode are skipped (not an error). The C++ reader must do the same.

### 4.2 Song document JSON (`songs.document`)

Encoder: default `JSONEncoder` → **Dates are Doubles in seconds since 2001-01-01
(reference date)**, UUIDs upper-case strings, optionals omitted when nil, key order
unspecified, `/` escaped as `\/` (any JSON reader accepts both; C++ may write `/`).
Float fields are written as the shortest decimal of the `Float` (`0.7`, not
`0.699999988079071`). C++ writes them as `double(std::to_chars(float))` so that
documents stay clean (Swift reads either). Non-finite numbers make Swift's encoder
throw; C++ must refuse them too.

Required (R) keys make the decoder fail when missing. **A failure anywhere inside a
present key makes the whole `Song` undecodable and the Swift app silently hides that
song.** Example: `analysis` without `barOffset`, verified with the Swift decoder.

| Object | Key | Type | R/O | Notes |
|---|---|---|---|---|
| **Song** | `id` | UUID string | R | upper-case |
| | `title`, `artist`, `album` | string | R | |
| | `durationSeconds`, `sampleRate` | double | R | |
| | `sourceFileName` | string | R | `source.<ext>` |
| | `originalPath` | string | R | reference only, never touched |
| | `artworkFileName` | string | O | `artwork.png`/`artwork.jpg` |
| | `stems` | object `{stemKind: relativePath}` | O (default `{}`) | keys = StemKind raw values; paths `stems/<lower-case uuid>/<stem>.wav` |
| | `separation` | SeparationRecord | O | |
| | `mixer` | MixerState | O | |
| | `isFavorite` | bool | O (false) | |
| | `dateImported` | date | R | reference-date seconds |
| | `lastPracticed` | date | O | |
| | `loops` | [SavedLoop] | O ([]) | |
| | `practice` | PracticeSettings | O (defaults) | |
| | `mixes` | [SavedMix] | O ([]) | |
| | `analysis` | SongAnalysis | O | |
| | `lyrics` | string | O | raw LRC/TXT |
| | `takes` | [Take] | O ([]) | |
| **SeparationRecord** | `modelID`, `modelName` | string | R | |
| | `quality` | `fast`\|`balanced`\|`max`\|`studio` | R | |
| | `date` | date | R | |
| | `elapsedSeconds` | double | R | |
| **MixerState** | `channels` | `{stemKind: ChannelState}` | R | |
| | `masterVolume` | float | O (1) | |
| | `vocalLeveling`, `stabilizeBacking` | bool | O (false) | |
| **ChannelState** | `volume`, `pan` | float | R | synthesized decoder: all four required |
| | `isMuted`, `isSoloed` | bool | R | |
| **SavedLoop** | `id` (UUID), `name`, `region` | | R | |
| **LoopRegion** | `start`, `end` | double | R | decoder does *not* re-validate |
| **PracticeSettings** | `rate`, `pitchSemitones`, `clickVolume` | float | O (1, 0, 0.8) | |
| | `metronome` | bool | O (false) | |
| | `countInBars` | int | O (0) | |
| **SavedMix** | `id`, `name`, `channels`, `masterVolume` | | R | |
| | `stabilizeBacking`, `vocalLeveling` | bool | O | absent in older mixes |
| **Take** | `id`, `name`, `fileName`, `date` | | R | `fileName` = `takes/<UPPER-UUID>.wav` |
| | `start`, `end` | double | O (0) | song seconds |
| | `rate` | double | O (1) | |
| | `volume` | float | O (1) | |
| | `isMuted` | bool | O (false) | |
| **SongAnalysis** (synthesized) | `version` | int | R | current 5 |
| | `stemsFolder` | string | R | `stems/<uuid>` |
| | `detectedBPM`, `bpmConfidence`, `detectedFirstBeat`, `keyConfidence` | double | R | |
| | `chords` | [ChordSegment] | R | |
| | `barOffset` | int | **R** | |
| | `detectedBeats` | [double] | O | |
| | `detectedKey`, `keyOverride` | MusicalKey | O | |
| | `detectedMeter` | MeterEstimate | O | |
| | `meterOverride` | Meter | O | |
| | `bpmOverride`, `firstBeatOverride` | double | O | |
| **MusicalKey** | `tonic` (int 0–11), `isMinor` (bool) | | R | |
| **ChordSegment** | `start`, `end`, `confidence` | double | R | |
| | `chord` | Chord | O | absent = no chord |
| **Chord** | `root` | int | R | |
| | `quality` | `""`\|`m`\|`7`\|`maj7`\|`m7`\|`sus2`\|`sus4` | O* | *if absent, legacy `isMinor` (bool) is required |
| | `bass` | int | O | omitted when equal to root |
| **MeterEstimate** | `meter`, `offset`, `division`, `confidence` | | R | |
| **Meter** raw values | `twoFour threeFour fourFour five32 five23 sixEight seven322 seven223 seven232 nine2223 nine2232 nine2322 nine3222 nine333 twelveEight` | | | |
| **StemKind** raw values / order | `vocals instrumental drums bass guitar piano other` | | | |

Golden example (abridged from the verified Swift output; the full pretty-printed
and compact files are committed as `app/tests/fixtures/golden/song-full.json` and
`song-full.compact.json` in WP1):

```json
{"id":"11111111-2222-4333-8444-555555555555","title":"T","artist":"A","album":"Al",
 "durationSeconds":180.5,"sampleRate":44100,"sourceFileName":"source.mp3","originalPath":"\/x\/y.mp3",
 "artworkFileName":"artwork.jpg","dateImported":700000000.25,"lastPracticed":700000200,"isFavorite":true,
 "stems":{"instrumental":"stems\/abc\/instrumental.wav","vocals":"stems\/abc\/vocals.wav"},
 "separation":{"modelID":"zfturbo-vocals-v1","modelName":"M","quality":"balanced","date":700000100,"elapsedSeconds":2.07},
 "mixer":{"channels":{"vocals":{"volume":0.7,"pan":0,"isMuted":true,"isSoloed":false},
                      "instrumental":{"volume":1,"pan":-0.25,"isMuted":false,"isSoloed":false}},
          "masterVolume":1,"vocalLeveling":false,"stabilizeBacking":true},
 "loops":[{"id":"AAAAAAAA-…","name":"Loop 1","region":{"start":8,"end":16}}],
 "practice":{"rate":0.75,"pitchSemitones":-2,"metronome":true,"countInBars":1,"clickVolume":0.8},
 "mixes":[{"id":"BBBBBBBB-…","name":"Mix 1","channels":{…},"masterVolume":1,"stabilizeBacking":true,"vocalLeveling":false}],
 "analysis":{"version":5,"stemsFolder":"stems\/abc","detectedBPM":120,"bpmConfidence":0.9,"detectedFirstBeat":0.5,
   "detectedBeats":[0.5,1,1.5],"detectedKey":{"tonic":7,"isMinor":false},"keyConfidence":0.8,
   "chords":[{"start":0,"end":2,"chord":{"root":7,"quality":""},"confidence":0.7},
             {"start":2,"end":4,"chord":{"root":0,"quality":"maj7","bass":4},"confidence":0.6},
             {"start":4,"end":5,"confidence":0.1}],
   "detectedMeter":{"meter":"sixEight","offset":1,"division":3,"confidence":0.4},
   "meterOverride":"nine2232","bpmOverride":96,"firstBeatOverride":0.25,
   "keyOverride":{"tonic":4,"isMinor":true},"barOffset":2},
 "lyrics":"[00:01.00]Hello",
 "takes":[{"id":"CCCCCCCC-…","name":"Take 1","fileName":"takes\/CCCCCCCC-….wav","date":700000300,
           "start":1.5,"end":9.25,"rate":0.75,"volume":1,"isMuted":false}]}
```

Compatibility rule until the Swift app is retired: **the C++ app writes no keys that
are not in this table.** The Swift decoder ignores unknown keys, but its next save
would drop them. Any new state goes into `settings.json` (§4.7).

### 4.3 Files inside the data root

```
<root>/library.sqlite (+ -wal, -shm)
<root>/Models/                          worker model weights (both backends share the folder)
<root>/Logs/worker.log                  worker stderr, appended
<root>/WorkerHome/                      worker $HOME (and USERPROFILE/APPDATA on Windows)
<root>/Songs/<UPPER-UUID>/              song directory (only place the app deletes)
  source.<ext>                          managed copy; ext = lower-cased import extension
  artwork.png | artwork.jpg             import: png if PNG magic 89 50 4E 47, else jpg; setArtwork(): artwork.jpg (JPEG q 0.9, ≤1000 px square)
  stems/<lower-uuid>/<stem>.wav         one folder per separation job; previous stems/ folders removed after success
  stems/<lower-uuid>/vocals.leveled.wav          32-bit float, same rate/channels as vocals
  stems/<lower-uuid>/.vocals.leveled.partial.wav temp, renamed when complete
  stems/<lower-uuid>/stable-backing-v1/<stem>.wav backing copies (all non-vocal stems), float
  stems/<lower-uuid>/.backing-<UPPER-UUID>/      temp folder, renamed atomically to stable-backing-v1
  waveform-<stemsFolder with "/"→"-">.json       e.g. waveform-stems-<lower-uuid>.json: JSON array of 1600 floats
                                                  (ARCHITECTURE.md says waveform-<job-id>.json; the code is authoritative)
  click-<fnv1a64 lower-hex, no padding>.wav      stereo 32-bit float, song length; older click-* files deleted
  click-<…>.wav.partial                          temp
  takes/<UPPER-UUID>.wav                         mono, 24-bit integer PCM, stems' sample rate, exactly song length
  takes/.<UPPER-UUID>.wav.partial                temp
```

Other file contracts:

* **Click file name**: `signature = sprintf("%.4f-%.4f-%d-%d", bpm, firstBeat, clickDivision, clickOffset) + meter.rawValue`;
  FNV-1a 64 (offset 1469598103934665603, prime 1099511628211) over the UTF-8 bytes of
  `stemsFolder + signature`, then, if a beat map applies, XOR-multiply each beat time's
  IEEE-754 bit pattern and finally the shift's bit pattern.
* **Separation job**: request `output_dir` = `<song>/stems/<lower-uuid>` (must not exist);
  the result maps to relative `stems/<lower-uuid>/<file name>`.
* **Takes backup** (outside the library only): `<chosen parent>/Takes - <title≤48, "/" ":" control chars → "-"> - <first 8 chars of upper UUID>/<n> - <take name≤48 safe>.wav`.
* **Export names**: `"<song> - <Mix|Vocals|Backing|<stem raw>>[ (<speed%>%)].<wav|flac|mp3>"`; "all stems" folder `"<title> - Stems"`, then `" 2"`, `" 3"` … on collision.
* **Export formats**: WAV stereo 24-bit int LE; FLAC stereo 24-bit; MP3 = FFmpeg
  `-nostdin -hide_banner -v error -y -i <wav> -codec:a libmp3lame -b:a 320k -f mp3 <out>`.

### 4.4 Worker protocol

`docs/WORKER_PROTOCOL.md` v1 stays authoritative. The C++ encoder must match
`WorkerRequest.encodedLine()`: one JSON object with **sorted keys, slashes unescaped**,
all values strings, `\n`-terminated. Request ids are **lower-case** UUIDs. Additive v1
fields (old clients ignore them): `hello.backend` (`mlx`|`torch`), `hello.device` (e.g.
`gpu:0`, `cpu`, `cuda:0`), `hello.devices` (list), and `transcription` is reported
truthfully.

### 4.5 Separation outputs

`<stem>.wav` per catalog stem, all with the same length and sample rate (the player
rejects mismatches). Studio outputs are stereo 44.1 kHz float32. Torch outputs must
meet the same constraints; a pytest checks this.

### 4.6 Data root and worker locations per OS

| OS | Data root | Embedded worker python | Fixed worker PATH |
|---|---|---|---|
| macOS | `~/Library/Application Support/GuitarCompanion` (same as Swift) | `<App>.app/Contents/Resources/worker/python/bin/python3` (flags `-I -B`) | `/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin` |
| Windows | `%LOCALAPPDATA%\GuitarCompanion` (not roaming: models are GBs) | `<install dir>\worker\python\python.exe` (`-I -B`) | `<python dir>;%SystemRoot%\System32;%SystemRoot%` |
| Linux | `$XDG_DATA_HOME/GuitarCompanion`, default `~/.local/share/GuitarCompanion` | `$APPDIR/usr/lib/guitar-companion/worker/python/bin/python3` (`-I -B`) | `/usr/local/bin:/usr/bin:/bin` |

Lookup order (unchanged semantics): `GC_WORKER_PYTHON` env → embedded runtime → dev sidecar
file (`-I` only). Arguments: `-m gc_worker --model-dir <root>/Models [--backend X --device Y]`.

### 4.7 Settings (not part of the shared library)

The Swift app uses `UserDefaults` (`appLanguage` = `el`|`en`, absent = automatic;
`appAppearance` = `light`|`dark`, absent = system; `tunerReference` = Double, default 440;
`rigSettings` = JSON `Data` of `RigSettings`). The JUCE app stores the **same keys with the
same JSON shapes** in `<root>/settings.json`. It adds `workerBackend`
(`auto`|`mlx`|`torch`), `workerDevice` (`auto`|`cpu`|`cuda`) and `audioDevice` (the
AudioDeviceManager state XML as a string). `rigSettings` adds `inputDeviceName` and
`pluginID` (`{"format":"VST3|AudioUnit|LV2","identifier":"<PluginDescription::createIdentifierString()>"}`)
and keeps the Swift `plugin` triple (`{"type","subtype","manufacturer"}` as UInt32) for
AUs on macOS. RigSettings keys (all optional on decode, defaults in parentheses):
`inputGainDB` (0), `bass` `mid` `treble` (0), `drive` (0), `delayMix` (0), `delayTime`
(0.35), `delayFeedback` (0.3), `reverbMix` (0), `outputVolume` (0.8), `monitoring` (true),
`latencyNudgeMS` (0), `inputChannel` (0), `inputDeviceUID` (nil), `bufferFrames` (128),
`plugin` (nil). An optional one-time import of the Swift preferences on macOS
(CFPreferences, domain `app.guitarcompanion.GuitarCompanion`) is part of WP18. WP18 adds
`importedSwiftPreferences` (`true` once the import ran) and `mainWindow` (the main window's
`ResizableWindow::getWindowStateAsString`).

---

## 5. Work packages

Rules for every WP: TDD (failing Catch2/pytest test first, paste red and green
output in the WP notes), work on a `feature/juce-wp<N>-<name>` branch off
`feature/juce-port` (or directly on `feature/juce-port` if the owner prefers), run
`scripts/test-juce.sh` green on macOS locally, and keep CI green on all three OSes. Never
loosen a Swift test tolerance without writing down why. Size: about 1–3k lines
including tests.

"Owns" lists the files a WP may create or change. WPs with disjoint "Owns" sets and
satisfied dependencies can run in parallel. `app/CMakeLists.txt` and
`cmake/Dependencies.cmake` are frozen after WP0: later WPs add sources only through
their own `core/src/<area>/CMakeLists.txt` (globbing is not used; each area file
lists its sources).

### Dependency graph and parallel groups

```
G0  WP0
G1  WP1                      WP11a   WP12            (WP12 needs only WP1 → starts as soon as WP1 lands)
G2  WP2  WP3  WP4  WP6b      WP11b
G3  WP5a WP6a WP7  WP8  WP10
G4  WP5b
G5  WP9  WP13
G6  WP14 WP15 WP16 WP17
G7  WP18
G8  WP19 WP20
G9  WP21
```

| WP | Depends on | Can run in parallel with |
|---|---|---|
| WP0 | – | – |
| WP1 | WP0 | WP11a |
| WP2 | WP1 | WP3, WP4, WP6b, WP11b, WP12 |
| WP3 | WP1 | WP2, WP4, WP6b, WP11b, WP12 |
| WP4 | WP1 | WP2, WP3, WP6b, WP11b, WP12 |
| WP5a | WP4 | WP6a, WP7, WP8, WP10 |
| WP5b | WP5a, WP6b | WP6a, WP7, WP8, WP10 |
| WP6a | WP4 | WP5a, WP5b, WP7, WP8, WP10 |
| WP6b | WP1 | WP2, WP3, WP4 |
| WP7 | WP2, WP3, WP4 | WP5a, WP5b, WP6a, WP8, WP10 |
| WP8 | WP4 | WP5a, WP5b, WP6a, WP7, WP10 |
| WP9 | WP5b, WP8 | WP13 |
| WP10 | WP3, WP4 | WP5a, WP5b, WP6a, WP7, WP8 |
| WP11a | WP0 | everything C++ |
| WP11b | WP11a | everything C++ |
| WP12 | WP1 | WP2–WP11 |
| WP13 | WP2, WP3, WP5b, WP6a, WP7, WP10, WP12 | WP9 |
| WP14 | WP12, WP13 | WP15, WP16, WP17 (after WP9 for WP17) |
| WP15 | WP12, WP13 | WP14, WP16 |
| WP16 | WP12, WP13 | WP14, WP15 |
| WP17 | WP9, WP12, WP13 | WP14, WP15, WP16 |
| WP18 | WP12, WP17 | – |
| WP19 | WP14–WP18 | WP20 |
| WP20 | WP11b, WP12 (skeleton); final run after WP19 | WP19 |
| WP21 | all | – |

---

- [x] **WP0 — Scaffold, dependencies, CI**
  * Done. Deviations: deps are commit archives + SHA256 (SQLite: SHA3-256) cached in
    `build/juce/_downloads` (FetchContent extracts per build tree; CI caches that dir, not
    `_deps`); utfcpp v4.2.0 added (TagLib submodule); TagLib `WITH_ZLIB=OFF`; no
    `Packaging.cmake` yet (packaging WP); `gc_tests` keeps one `ScopedJuceInitialiser_GUI`
    via a Catch2 listener; Linux GUI tests run under Xvfb + openbox (JUCE windows need WM
    atoms); CI runs pytest on macOS only (worker is MLX-only until WP11a).
    JUCE 8.0.18-security builds with CLT clang 21 + macOS 27.2 SDK (Metal deprecation
    warnings only).
  * Goal: an empty but complete build on three OSes; proves the toolchain choices.
  * Inputs: §1; `scripts/test.sh` (behaviour to mirror).
  * Deliverables: `app/CMakeLists.txt`, `CMakePresets.json`, `app/cmake/*.cmake` (all pins
    of §1.3 with SHA/hash), `app/LICENSE` (AGPL-3.0), empty `gc_core`, `gc_hosting` and `gc_ui`
    libraries, a "hello window" `GuitarCompanion` app, `gc_tests` with one smoke test per
    lib, `gc_test_plugin` (VST3 gain), `CheckCoreIncludes`, `scripts/test-juce.sh`
    (configure → build → `gc_tests` with Catch2 JUnit report → localisation check stub
    → `uv run pytest -q` unless `SKIP_PYTHON=1`; arguments pass through as Catch2 filters),
    `.github/workflows/juce.yml` (macos-latest arm64, windows-latest + MSVC via
    `ilammy/msvc-dev-cmd` + Ninja, ubuntu-24.04 with ALSA/JACK/X11/freetype/fontconfig/curl
    dev packages and `xvfb-run`; caches `build/juce/_deps` and uv), `.gitignore` entries.
  * Verification items closed here: JUCE `8.0.18-security` builds with CLT clang 21 and the
    27.2 SDK (else pin the 26.5 SDK); `juce_add_gui_app` + Ninja produce a launchable `.app`
    without Xcode; VST3/AU/LV2 hosting flags compile; pffft + signalsmith-linear (PFFFT
    mode) link; reproc builds on MSVC.
  * Test spec: smoke tests only (`SmokeTests.cpp`: JUCE version string, SQLite version,
    Stretch instantiation, pffft 1024-point round trip).
  * Owns: `app/**` scaffold files, `scripts/test-juce.sh`, `.github/workflows/juce.yml`, `.gitignore`.
  * Size: ~700 lines.

- [x] **WP1 — Domain model and the Swift-compatible JSON codec**
  * Done. Namespaces: model types in `gc` (`gc::Song`, `gc::MixerState`, `gc::Chord`, `gc::Meter`,
    `gc::RigSettings`, `gc::AppPaths`, `gc::Uuid`, `gc::Date`), codec in `gc::persist`
    (`encodeSong`/`encodeSongDocument`, `decodeSong`/`decodeSongDocument`/`tryDecodeSongDocument`,
    plus `encode*/decode*` per part; strict readers in `persist/JsonFields.h`, number writers in
    `persist/JsonNumbers.h`). `gc::Date` = seconds since 2001 (`fromUnix`/`unixSeconds`).
    Red/green: every behaviour was red first (stubs: e.g. domain 42/44 cases failing, codec 3/9,
    rig/paths 11/11), then green; full suite `All tests passed (3088 assertions in 125 test cases)`
    and `swift-compat: all checks passed`.
  * swift-compat (`app/tools/swift-compat/run.sh generate|verify`, scratch path `build/swift-compat`):
    `generate` writes `golden/{song-full,song-full.compact,song-legacy-minimal,rig-lead,rig-full}.json`
    with the Swift encoder (sorted keys) and `golden/song-full.keys.json`: for every key path of the
    full song, whether the Swift decoder still accepts the document with that key removed or `null`.
    `SongCodecTests` replays that table against the C++ decoder (131 paths, 2 checks each).
    `verify` fails when a golden file no longer matches the Swift encoder or when the C++-written
    `golden/cpp/*.json` do not decode to the expected Swift values. `GC_UPDATE_GOLDEN=1 gc_tests
    "[golden]"` rewrites `golden/cpp/*`. `scripts/test-juce.sh` runs `verify` on macOS when `swift`
    exists (`SKIP_SWIFT_COMPAT=1` skips it); the JUCE workflow now also triggers on
    `Sources/GuitarCompanionCore/**`. Golden files are `-text` (byte-exact on Windows).
  * Swift decoder facts verified (probe + key table): integral floats (`1.0`, `1e0`) decode as Int,
    `1.5` does not; Bool only from true/false; Float rejects magnitudes above `Float.max`; UInt32
    range enforced; unknown StemKind dictionary keys fail; `null` = absent for optional keys only;
    `MusicalKey` and `LoopRegion` are not normalised/validated on decode, `Chord` is; UUIDs either
    case, exact 36-char form.
  * Deviations: Int fields accept the 32-bit range only (Swift: 64-bit; no real document comes
    near it). Calendar: `gc::Calendar` (UTC-offset function + first weekday); the Swift tests use
    Europe/Athens, the C++ port uses fixed UTC+2 (identical for the test dates, before DST) plus a
    separate DST test. `Chord::secondaryName` takes a language code instead of a `Locale`.
    `AppPaths::Platform::linuxOS` (`linux` is a GNU macro). Persistence tests that go through
    `LibraryStore` in Swift (`loopsAndPracticeSettingsPersistWithTheSong`,
    `mixesPersistWithTheSongAndOldSongsDecode`) are ported through the codec; the ExportSelection
    lines of `roundTripsThroughJSON` move to WP7. `RigSettings` adds `inputDeviceName` and
    `pluginID` (`gc::PluginReference {format, identifier}`); the Swift triple is
    `gc::AudioUnitTriple` (`plugin`); `applyingTone` keeps the new fields too.
  * Files outside the "Owns" list, kept minimal: `tests/{support,analysis,studio,library}/CMakeLists.txt`
    and test files there (`UuidTests`, `DateTests`, `MusicTheoryTests`, `MeterTypeTests`,
    `RigSettingsTests`, `AppPathsTests`), `core/src/{analysis,studio,library}/CMakeLists.txt`,
    `tests/support/ExactFloatCompare.cmake` (`gc_tests_exact_float_compare(<files>)` silences
    -Wfloat-equal for ported tests; headers use `GC_BEGIN/END_EXACT_FLOAT_COMPARE` from
    `support/Warnings.h`), `scripts/test-juce.sh`, `.github/workflows/juce.yml` (paths).
  * For later WPs: `SongAnalysis.h` is data only; WP6b adds its logic (declare methods there).
    `MixerState::operator[]` non-const inserts like Swift's subscript setter; read through a const
    reference. `ModelSelection` was not ported (owned by WP3). WP2 should skip rows with
    `tryDecodeSongDocument`. Test helpers: `tests/domain/SampleSong.h` (`gc::test::sampleSong`),
    `tests/persist/GoldenFiles.h`.
  * Goal: every persisted type plus its codec, proven byte-compatible both ways.
  * Inputs: §2.1 Domain rows, §4.2, §4.7; Swift `Domain/*`, `Analysis/{MusicTheory,Meter,SongAnalysis(data)}.swift`, `Studio/RigSettings.swift`, `Support/AppPaths.swift`.
  * Deliverables: `core/domain/*` (Song, StemKind, MixerState, PracticeData, LoopRegion, Take,
    PracticeStats incl. PracticeTracker/PracticeDuration, PracticeSessionState,
    PracticePreset, SongInfo/WebMetadata), `core/analysis/{MusicTheory,Meter}.*`,
    `core/analysis/SongAnalysis.h` (fields only), `core/studio/RigSettings.*`,
    `core/library/AppPaths.*` (per-OS roots, §4.6), `core/persist/SongCodec.*`,
    `core/persist/JsonNumbers.*` (float shortest, date epoch helpers), `core/support/Uuid.*`
    (upper/lower formatting, parse either case); fixtures `golden/song-full.json`,
    `song-full.compact.json`, `song-legacy-minimal.json` (only required keys, legacy
    `isMinor` chord), `rig-lead.json`. Golden files are produced by
    `app/tools/swift-compat` (SwiftPM package with a path dependency on the repo root,
    built in a temp dir; it also decodes the C++-written fixtures and exits non-zero on
    failure; run by `scripts/test-juce.sh` on macOS when `swift` is available, and in the macOS CI job).
  * Test spec (port): MixerStateTests, PracticeDataTests (without `WaveformTests`), SavedMixTests
    (without `ExportSelectionTests`), PracticePresetTests, PracticeStatsTests (without
    `PracticeSessionStoreTests`), SongInfoTests (+ `WebMetadataTests`), `MusicTheoryTests`, `RigSettingsTests` (in
    GuitarRigTests.swift), TakeTests `takesPersistAndOlderDocumentsDecode`, LibraryStoreTests
    `layoutIsRootedAtTheGivenDirectory`; new `SongCodecTests` (golden round trip, required-key
    enforcement, floats, dates, UUID case, unknown keys ignored, non-finite rejected).
  * Owns: `app/core/{include/gc,src}/{domain,persist,support}/**` (except `domain/ModelSelection.*` → WP3, `support/{TextFold,Localization}.*` → WP2/WP12, `persist/{SettingsStore,LanguageSettings,AppearanceSettings}.*` → WP12), `analysis/{MusicTheory,Meter,SongAnalysis.h}`, `studio/RigSettings.*`, `library/AppPaths.*`, `app/tools/swift-compat/**`, `app/tests/{domain,persist}/**`, `app/tests/fixtures/golden/**`.
  * Size: ~2.5k lines.

- [x] **WP2 — Library: SQLite store, manager, query**
  * Done. `gc::LibraryStore` (`deleteSong` for Swift `delete(id:)`, `LibraryStoreError`),
    `gc::LibraryManager` (`LibraryError` with a `Kind`), `gc::LibraryQuery`/`LibrarySection`/`LibrarySort`,
    `gc::TimeFormatting::clock`, `gc::text::{fold,equalsFolded,containsFolded,naturalCompare,trimWhitespace,
    prefixCharacters}` (utf8proc). Red/green: query+fold+time 17 of 20 `[library]` cases failing (the 3
    passing were the existing AppPaths ones), store 13/13, manager 15/20 (the 5 passing were "never
    touches X" guards that a no-op stub satisfies trivially), compat 3/3 (missing fixtures), then green;
    full suite `All tests passed (3283 assertions in 178 test cases)` and `swift-compat: all checks passed`.
  * Shared library both ways: `swift-compat generate` also writes `golden/library.sqlite` with the Swift
    `LibraryStore` (golden full + legacy songs, two practice sessions, one undecodable row inserted with
    raw SQL); `LibraryCompatTests` reads it in C++ and compares every stored column (schema text in
    `sqlite_master`, ids, Unix/reference-date reals via `quote()`, favorite, document type, journal mode)
    with a C++-written library; `GC_UPDATE_GOLDEN=1 gc_tests "[golden]"` writes `golden/cpp/library.sqlite`
    and `swift-compat verify` opens it with the Swift `LibraryStore` (same songs, sessions and columns).
    SQLite files are checked by content and columns, not bytes (page layout is not a contract).
  * Deviations: `LibraryManager` references the store (it must outlive the manager). `leveledVocals` is
    synchronous and takes a `VocalRenderer` (`(vocals, destination)`; WP7 passes `VocalLeveler::render`),
    removes the partial file when rendering fails; its three Swift tests are ported with a copying
    stand-in renderer (WP7 adds the real-leveler versions). Path resolution is stricter than Swift: any
    `\`, any `:` (drive letters, NTFS streams) and a leading `/` are rejected; `..` that stays inside is
    normalised like `standardizedFileURL`; symbolic links anywhere on the way must not leave the song
    folder (`weakly_canonical`). The backup check resolves links on both sides; backup names count 48
    grapheme clusters and also replace `\` (all OS) and `*?"<>|` (Windows). Text is bound with explicit
    lengths (Swift stops at NUL). Sorting: folded (NFC, case fold, marks stripped) code-point order with
    ASCII digit runs by value, ties broken by the exact text (Foundation's collation may differ for
    punctuation and accented letters, §6 #11). `LibraryManagerTests` builds the imported song directly
    (AudioImporter is WP4); `TextFoldTests` live in `tests/library`.
  * Files outside the "Owns" list, kept minimal: `core/src/support/CMakeLists.txt` (adds `TextFold.cpp`),
    `app/tools/swift-compat/Sources/swift-compat/main.swift` (library generate/verify),
    `tests/fixtures/golden/{library.sqlite,cpp/library.sqlite}`. Test helpers for later WPs:
    `tests/library/LibraryTestSupport.h` (`TempDir`, `writeTone` float WAV, `RawDatabase`).
  * Goal: safe library operations on the shared format.
  * Inputs: §4.1, §4.3; `Library/*.swift` (without SeparationService).
  * Deliverables: `core/library/{LibraryStore,LibraryManager,LibraryQuery,TimeFormatting}.*`
    (leveled-vocals method stubbed behind an interface, filled by WP7), utf8proc folding helpers
    (`core/support/TextFold.*`), `golden/library.sqlite` created by the Swift app via
    swift-compat and read by C++, plus the reverse check.
  * Test spec: LibraryStoreTests, LibraryManagerTests (all except the 3 leveled-vocals tests),
    LibraryQueryTests (+ `TimeFormattingTests`), `PracticeSessionStoreTests`,
    PracticeExperienceTests (`takeBackupIsIndependentAndNeverOverwrites`,
    `clearingFiltersRetainsSort`); new: practice_sessions epoch test, undecodable row skipped,
    path-escape cases for Windows separators.
  * Owns: `app/core/*/library/**` (except AppPaths), `core/*/support/TextFold.*`, `app/tests/library/**`.
  * Size: ~1.8k lines.

- [x] **WP3 — Child processes and worker client**
  * Done (branch `feature/juce-port-wp3`). Namespaces `gc::process` (`ChildProcess`, `ProcessSpec`,
    `run`, `CancelToken`, `ToolLocator`) and `gc::worker` (`WorkerRequest`, `decodeEvent`,
    `LineBuffer`, `WorkerLaunch`, `WorkerOptions`, `WorkerLocator`, `WorkerClient`, `SeparationJob`,
    `WorkerClientError`); `gc::ModelSelection`, `gc::PracticeGoal` (`modeFor`, `presetFor`,
    `availableGoals`). Red/green per behaviour (protocol 18/19 red, ModelSelection 9/9, ChildProcess
    13/15, ToolLocator 3/5, WorkerLocator crash-red, WorkerClient 11/15; the few early passes were
    stubs that trivially satisfied negative checks), full suite
    `All tests passed (3421 assertions in 205 test cases)`, pytest `169 passed`, swift-compat passed.
  * Backend/device choice: `WorkerOptions {WorkerBackend auto|mlx|torch, WorkerDevice auto|cpu|cuda}`
    (`toString`/`parse*` = the `workerBackend`/`workerDevice` settings values) →
    `WorkerLocator::launch(paths, context, options)` appends `--backend`/`--device` only when not
    `auto` (a default launch equals the Swift one). "Use CPU" = `{automatic, cpu}`. `WorkerInfo`
    adds `backend`, `devices`, `startupError`; `device` = hello `device`, else `mlx_device`.
  * **JUCE × reproc finding:** JUCE's static initialiser raises `RLIMIT_NOFILE` to `RLIM_INFINITY`
    (macOS, where the hard limit is unlimited); reproc's forked child then refuses to exec
    (`max_fd > 2^20` → EMFILE, reported with a stale errno as "Invalid argument"). `ChildProcess`
    caps the soft limit at 65536 before every start. WP4's `keepFileLimitSpawnable` can switch to
    `ChildProcess`/`process::run`.
  * Windows: the worker gets `-X utf8` (after `-I`, which ignores `PYTHONUTF8`), otherwise stdin
    and every non-ASCII request path would decode with the ANSI code page. Windows env per §3 #17
    (`PATH=<python dir>;%SystemRoot%\System32;%SystemRoot%`, `SYSTEMROOT`/`WINDIR` default
    `C:\Windows`). Every OS also gets `TORCH_HOME=<Models>/torch`. `LineBuffer` drops a trailing `\r`.
  * Integration test `WorkerIntegrationTests.cpp` (`[integration][python]`): launches the real
    worker via `WorkerLocator` (minimal env, `-I`, `--backend torch --device cpu`) and checks
    hello + the torch catalog + ModelSelection. Interpreter: `GC_TEST_WORKER_PYTHON`, else
    `worker/.venv`; SKIPs without one (C++ CI jobs). `scripts/test-juce.sh` now runs
    `uv sync --locked --extra $GC_WORKER_BACKEND` before gc_tests (unless `SKIP_PYTHON=1`) so it
    runs locally (outside WP3's Owns, minimal change). Other child-process tests use any Python 3
    (`GC_TEST_PYTHON`, fixed paths, then PATH without the Windows Store alias), via
    `tests/process/TestPython.h`.
  * Deviations: blocking API instead of async (`hello()`, `listModels()`, `transcribe()` block the
    caller; `separate()` returns a `SeparationJob` whose `next()` blocks; callers use a thread pool).
    Transcription cancellation uses `process::CancelToken` (throws `cancelled` at once and sends
    `cancel`); an unsupported language/capability throws `WorkerClientError::transcriptionUnavailable`
    (Swift: `TranscriptionError.unavailable`, owned by WP10). `TranscribedWord` and
    `transcriptionLanguages()` live in `WorkerProtocol.h` (WP10 can alias them). `cancel(jobID)`
    does not launch a stopped worker (Swift did, harmlessly). Result stem paths must be absolute
    (else the event is `unknown`). `stub_worker.py` copied to `app/tests/fixtures/` with the
    transcription path check by file name. `ModelSelection.cpp` was added to
    `core/src/domain/CMakeLists.txt` (one line); its tests are in `tests/worker/`.
    `quickMixChoicesRespectAvailableTracks` was already ported by WP1.
  * For later WPs: `process::run(spec, input, &token)` collects stdout/stderr without deadlock and
    terminates on cancel (URLDownloader, FFmpeg); `ProcessSpec::Errors::appendToFile` appends
    (reproc's own path redirect would overwrite). `ToolLocator::ffmpeg()/ytDlp()` use the fixed
    per-OS directories. `WorkerLocator::currentContext()` reads `GC_WORKER_PYTHON`, the packaged
    runtime and `worker-python.txt` next to the executable.
  * Goal: argv-only process wrapper and the full worker client.
  * Inputs: §4.4, §4.6; `Worker/*.swift`, `Support/ToolLocator.swift`, `Domain/ModelSelection.swift`, `Fixtures/stub_worker.py`.
  * Deliverables: `core/process/{ChildProcess,ToolLocator}.*` (reproc++; empty env + explicit
    vars; stdin write/close; stderr to log file; kill; exit status), `core/worker/{WorkerProtocol,
    LineBuffer,WorkerClient,WorkerLocator}.*`, `core/domain/ModelSelection.*`. The client
    relaunches lazily, fails pending requests with `workerExited` on exit, and handles
    one-shot and job routing like the Swift actor.
  * Test spec: WorkerProtocolTests, WorkerClientTests (stub worker via the test machine's
    `python3`; Windows CI uses the runner's Python), WorkerLocatorTests (per-OS expectations),
    ModelSelectionTests, PracticeExperienceTests `goalsPickModeAndAudibleTracks`,
    `quickMixChoicesRespectAvailableTracks`, ExportOptionsTests
    `toolLocatorSearchesOnlyTheGivenDirectories`; new: `ChildProcessTests` (argument with
    spaces, quotes and `;&|$` reaches the child verbatim; environment is exactly the given one;
    non-ASCII path on Windows).
  * Owns: `app/core/*/{process,worker}/**` (except SeparationService), `domain/ModelSelection.*`, `app/tests/{process,worker}/**`.
  * Size: ~2k lines.

- [x] **WP4 — Audio foundations: file I/O, decoding, import, stretcher**
  * Done. API: `gc::audio::AudioFileIO` (`makeFormatManager`, `openReader`, `createWriter`/`write`
    with `WriterSpec{FileType wav|flac, SampleFormat int16|int24|float32}`, `WriterSpec::scratch()` =
    float WAV, `readAll`); `gc::AudioSniffer`, `gc::AudioDecoders::open(file, container,
    DecoderOptions{ffmpeg argv prefix, scratchDirectory, systemDecoders})` → `gc::DecodedAudio`
    (owns FFmpeg's temp WAV) or `gc::DecodeError{unreadable|decoderMissing}`; `gc::MetadataReader`
    (TagLib, `complexProperties("PICTURE")` for artwork, wide paths on Windows); `gc::Artwork`
    (`squareCrop`, `imageExtension`); `gc::AudioImporter(paths, decoders).importFile(file, date)` →
    `gc::Song` or `gc::ImportError{kind, value}` (`what()` = the Swift `errorDescription` text);
    `gc::audio::Stretcher` (streaming: `prepare`/`reset`/`outputSeekLength`/`outputSeek`/`process`;
    offline: `processFile(src, dst, rate, semitones, spec)` → peak, exact length
    `round(len/rate)`, aligned like `SignalsmithStretch::exact()` but chunked, fixed seed).
    Red/green: every behaviour was red first against stubs (sniffer 3/4 cases failing, file I/O 7/7,
    artwork 5/5, metadata 3/4, decoders 5/7, importer 11/11, stretcher 10/10), then green; a
    mutation (no `outputSeek`) makes the latency test fail by 87–130 ms. Full suite:
    `All tests passed (3333 assertions in 173 test cases)`, `swift-compat: all checks passed`.
  * Verified: JUCE's `WindowsMediaAudioFormat` only claims `.mp3 .wmv .asf .wm .wma` (it uses the
    old WM ASF reader), so **M4A/AAC use the FFmpeg fallback on Windows as on Linux**; CoreAudio
    decodes M4A and ADTS on macOS. `makeFormatManager` never registers Windows Media, so MP3 uses
    JUCE's decoder on every OS. The decoder is chosen from the sniffed container, not the extension.
  * Deviations: FFmpeg runs through a small reproc++ helper in `AudioDecoders.cpp` (argv only, empty
    environment plus `SYSTEMROOT`/`WINDIR` on Windows, stdin/stdout discarded, stderr captured,
    15 min deadline) because WP3's `ChildProcess` did not exist yet; switch it to `ChildProcess`
    later. The caller passes the FFmpeg argv (ToolLocator is WP3's). New `ImportError` kind
    `decoderMissing` ("Decoding .<ext> files needs FFmpeg. Install FFmpeg and try again.").
    Symlinks are resolved on the last path component only (Swift resolves every component).
    New fixtures `plain.aac` (ADTS) and `tagged.mp3` (ID3 with padded title, blank artist, JPEG
    cover), both synthetic (ffmpeg lavfi). `tests/support/AudioTestSupport.h` (header-only:
    `TempDirectory`, `fixture`, `writeTone`, `readAll`, `zeroCrossingFrequency`, `audioPeak`) and
    `tests/audio/AudioFileIOTests.cpp` are outside the original "Owns" list.
    `cmake/Dependencies.cmake` (frozen) got a one-line fix: the gc_taglib include tree now also
    copies TagLib's `*.tcc` templates (`tlist.h` includes `tlist.tcc`; any TagLib use failed to compile).
  * **For WP3 (and anyone spawning processes):** JUCE raises `RLIMIT_NOFILE` to `RLIM_INFINITY` at
    static init on macOS; reproc then refuses to fork (soft limit > 2^20 → `-EMFILE`, reported as a
    stale `EINVAL` "Invalid argument"). `AudioDecoders.cpp` lowers the soft limit to 65536 before
    spawning (`keepFileLimitSpawnable`); `ChildProcess` needs the same.
  * For WP5b/WP7: the Stretcher's `process()` does not allocate after `prepare()` (Signalsmith only
    resizes within reserved capacity). Signalsmith output differs between channels by ~1e-5 even for
    identical inputs. Offline clamps are 0.25…4 and ±24 st; player limits stay with WP5b/WP7.
    CI note: real-FFmpeg tests skip unless `ffmpeg` is in `/usr/bin`, `/usr/local/bin` or
    `/opt/homebrew/bin`; the stand-in FFmpeg tests need `python3`/`python` on `PATH` (else skip).
  * Goal: everything that reads/writes audio files, plus the shared Stretcher.
  * Inputs: §1.3 decoding table; `Import/{AudioImporter,AudioSniffer,Artwork}.swift`.
  * Deliverables: `core/audio/AudioFileIO.*` (format manager per OS, WAV/FLAC writers with
    explicit bit depths, float WAV scratch files), `core/import/{AudioSniffer,AudioDecoders,
    MetadataReader,Artwork,AudioImporter}.*` (TagLib; FFmpeg fallback for M4A/AAC on Linux),
    `core/audio/Stretcher.*` (Signalsmith wrapper: streaming mode for the engine, offline
    `process(file→file, rate, semitones)` with latency compensation, returns peak).
  * Test spec: AudioImporterTests (fixtures plain.mp3, plain.flac, tagged.m4a, corrupt.mp3),
    AudioSnifferTests, ArtworkTests; new `StretcherTests` (length = in/rate ±1 block, pitch
    shift by an octave measured with zero crossings, latency compensation aligns an impulse
    within 2 ms).
  * Owns: `app/core/*/{import,audio/AudioFileIO*,audio/Stretcher*}`, `app/tests/{import,audio/Stretcher*}`, `app/tests/fixtures/*.{mp3,flac,m4a}`.
  * Size: ~2k lines.

- [x] **WP5a — Playback engine: lanes, transport, loops, mixer**
  * Done. API: `gc::audio::PlaybackEngine` (`load`/`unload`/`replaceStem(s)`, `apply(MixerState)`,
    `meterLevel`, `play`/`pause`/`stop`/`seek`, `setLoop(optional<LoopRegion>)`, `isPlaying`/`isLooping`/
    `currentTime`/`currentFrame`, `onPlaybackFinished` + `dispatchNotifications()`, device side
    `prepareToPlay(rate, maxBlock)`/`releaseResources()`/`render(buffer, start, n)`, `latencyFrames()`, test
    hook `renderOffline(seconds)`), `gc::audio::PlayerError` (`noStems`, `mismatchedStems`, new `unreadable`;
    `what()` = the Swift text), `LaneId` (stem / click / take), `LaneSource` (WAV/AIFF memory-mapped, other
    formats decoded into memory; stateless `read`), `PanGains`, `LaneMix`, `LoopBounds` +
    `loopCrossfade::{length, makeTail}`, `StemMeter`, `Limiter` (look-ahead 2 ms, ceiling 0.98, release
    50 ms, bit-exact unity below the ceiling). Red/green: against stubs 31 of 34 cases failed; the
    other three were diagnosed (a constant-1 stub passes "muting breaks cancellation" and "block size"
    — both fail against a silent stub; the allocation test is proven by a mutation that allocates in
    `renderBlock`: 80 allocations reported). More mutations caught: wrapping to A+1 (sample-exact loop
    test), no crossfade tail (click + exactness tests), resetting the frame in `prepareToPlay` (device
    restart test). Full suite `All tests passed (497462 assertions in 295 test cases)`, swift-compat
    passed. The engine tests also pass under ThreadSanitizer (scratch build with `-fsanitize=thread`),
    which reports the use-after-free when superseded graphs are freed early.
  * Design: one render callback; every lane reads `[frame, frame+count)` into the same submix offset,
    so alignment holds by construction (decision 9). Loops wrap the shared frame from B to A inside the
    callback; the last n = min(trunc(0.015·sr), A, (B−A)/4) frames of the loop come from a per-lane tail
    precomputed with the Swift formula when the loop is set (decision 14); a new test checks 12+ passes
    sample for sample. The position advances only through rendered frames and survives
    `releaseResources()`/`prepareToPlay()` (decision 16). Threads: the message thread builds an
    immutable `detail::Graph` (lanes, mixes, meters, loop, tails) and publishes `{seq, graph, intent}`
    through a single-writer seqlock; the render thread adopts the newest request at the start of a block
    (missed intermediate requests coalesce; `fromCurrent` intents continue from the render thread's own
    frame) and publishes `{appliedSeq, frame, playing, finished}` back the same way. Superseded graphs are
    freed on the message thread once `appliedSeq` passed them. While unprepared, the message thread
    applies requests itself. Gains/pan/master are atomics, smoothed with 5 ms linear ramps (per sample,
    so the output is identical for any block size; tested with 64/333/1024/4096).
  * Verified pan law (throw-away Swift probe of AVAudioMixerNode, recorded in the test): mono lanes use
    equal power `L = cos((p+1)π/4)`, `R = sin((p+1)π/4)` (−3 dB each at centre); stereo lanes use a linear
    balance (unity at centre, the far side `1−|p|`).
  * Deviations: RealtimeClockTests is re-expressed (no device, no host clock): device restart, requests
    while stopped, coalescing, block-size independence, no allocation in `render` (a replaced global
    `operator new`/`delete` in `RealtimeClockTests.cpp` counts allocations on the render thread only; no
    other test file may replace them) and a concurrent render-thread stress test.
    `onPlaybackFinished` is delivered by `dispatchNotifications()` (call it from a message-thread timer,
    e.g. the 30 Hz UI poll) instead of a posted task; a finish superseded by a later request is dropped
    like the Swift generation check. `unload()` resets length/duration to 0. A failed `load` keeps the
    previous stems. `invalidLoopsAreRejected` is not repeated (already in `LoopRegionTests.cpp`). Meters
    measure per render block (Swift: per 1024-frame tap). Memory-mapped lane files: a file truncated by
    another process while mapped can fault; on Windows a mapped file cannot be deleted, so unload before
    deleting a song.
  * **For WP5b:** insert the single Stretcher in `PlaybackEngine::renderBlock` where the comment says
    `[WP5b: the stretcher]`: call `renderSong(inputFrames)` (it consumes exactly that many song frames
    from the shared frame) into a submix sized for `maxBlock · maxRate + seek length`, stretch into the
    output block, then master/limiter. `prepareToPlay` receives the device rate; the engine currently
    renders at the song's rate, so a device/song rate mismatch must be resolved there (stretcher ratio
    plus transpose compensation, or open the device at the song rate — WP9). Extra lanes: add a
    `LaneSource` under `LaneId::click()` / `LaneId::forTake(id)` to `laneSources` and a `LaneMix` to
    `laneMixes`, then `publish(makeGraph(laneSources), continuing(isPlaying))`; `makeGraph` builds tails
    and order for every lane (meters exist for stems only). Count-in goes in `play()` (marked); the
    audible frame is `currentFrame() − latencyFrames()` (limiter) − stretcher latency − device latency.
    `prepareToPlay`/`releaseResources` must run on the message thread (JUCE's `AudioDeviceManager` does);
    the owner must stop rendering before destroying the engine.
  * Goal: sample-aligned multitrack rendering without speed/pitch.
  * Inputs: `Audio/MultitrackPlayer.swift`, `Audio/StemMeter.swift`, decisions 9, 14, 16.
  * Deliverables: `core/audio/{PlaybackEngine,Lane,LoopCrossfade,StemMeter,Limiter}.*`: load
    (same rate/length checks), stems/click/takes lanes, gains/pan from `MixerState`
    (equal-power pan identical to AVAudioMixer's? **verify by test against a recorded
    expectation**), play/pause/stop/seek, loop wrap with 15 ms equal-power tails, end-of-song
    callback, replaceStems without losing position, meters, offline `render(n)` test hook,
    device restart handling. Realtime-safe: no allocation or locks in `render` (lock-free
    command queue from the message thread).
  * Test spec: MultitrackPlayerTests (all 11), PracticeTransportTests (loop and alignment
    tests: `stemsStayAlignedAcrossLoopBoundaries`, `loopWrapsPlaybackBetweenAAndB`,
    `playingFromOutsideTheLoopJumpsToItsStart`, `clearingTheLoopContinuesToTheEnd`,
    `loopBoundaryIsCrossfadedWithoutAClick`, `invalidLoopsAreRejected`), RealtimeClockTests
    (re-expressed), StudioExperienceTests `meterReadsBothChannelsAndAppliesFader`.
  * Owns: `app/core/*/audio/{PlaybackEngine,Lane,LoopCrossfade,StemMeter,Limiter}*`, `app/tests/audio/{MultitrackPlayer,PracticeTransport,RealtimeClock}Tests.cpp`.
  * Size: ~2.5k lines.

- [x] **WP5b — Playback engine: speed/pitch, click lane, count-in, takes lanes, audible clock**
  * Done (branch `feature/juce-port-wp5b`). API added to `gc::audio::PlaybackEngine`: `setRate`/`rate`,
    `setPitchSemitones`/`pitchSemitones` (clamped with WP7's `gc::MultitrackPlayerLimits`), `setClickTrack(optional<File>)`,
    `setMetronomeEnabled`, `setClickVolume`, `setCountIn(optional<CountIn>)`, `setTakes(map<Uuid, File>)`,
    `setTakeVolumes`, `metronomeBeat(analysis)`, `chordGuide(analysis, transpose)`, `lyricIndex(rows)`,
    `songTime(renderSample)`, `renderClock()`, `setDeviceLatencyFrames`. New `gc::audio::ClickTrack::{buffer, write}`
    (Swift formula in Float math, 32-bit float stereo WAV written in 2^20-frame chunks) and
    `detail::StretchStage` (`PlaybackEngineStretch.*`: the Stretcher plus its buffers for one song rate,
    device rate and block size, built on the message thread and carried by the graph).
  * Design (decision 13, formula fixed by test): the stretcher sits after the submix and is **bypassed
    bit-exact** only at speed 1, pitch 0 on a device at the song's rate (tested against the file's samples).
    Every adopted request (play, seek, loop/lane change) starts a new *run*; the stretcher starts with the
    run's first block via `outputSeek` (reset + pre-roll from the playhead), so its output is the playhead's
    frame and it adds **no latency**. Playhead = anchor + output frames × step (step = speed · S/D song frames
    per device frame), re-anchored when the speed changes; the input is fed so the stretcher stays
    `inputLatency + step · outputLatency` ahead, and after a speed change that lead moves there by at most a
    quarter block per block (a fixed lead left the sound ~45 ms off the playhead after 1.25 → 0.5; tested).
    Audible frame = playhead − round((`latencyFrames()` (limiter) + device latency) × step), never before the
    run's first frame. Once a run stretches it keeps stretching back at unity until the next request (no
    click from leaving the stretcher mid-run). The count-in is a clip (`ClickTrack::buffer`) rendered in
    [start − lead, start) of the run, through the stretcher like the Swift count-in node; any later request
    (seek, loop, a different click file) drops it, the same click file is ignored (Swift behaviour).
    Clicks and takes are lanes (`LaneId::click()` gain = metronome ? clickVolume : 0; takes default 1).
  * **Song rate vs device rate (decided here):** the engine plays any song on any device rate: the stretcher
    runs at step = speed · S/D with transpose + 12·log2(S/D). `prepareToPlay` swaps the stage of the current
    graph in place (the device is stopped) and restarts the run at its playhead, keeping a running count-in.
  * Red/green: against stubs 32 of 38 new cases failed; the 6 that passed were diagnosed (silence/identity
    checks a stub satisfies: muted take, cancelling stems while slowed, unity output, a count-in without tempo,
    `isLooping` from WP5a, and pitch kept at 0.5× — that one got a currentTime check). Mutations caught: fixed
    stretcher lead, no bypass, no rate compensation, take volume ignored, latency not in (or not scaled by
    step in) the audible clock, plain reset instead of the output seek (60 ms gap), an allocation in the output
    seek, republishing the graph in `prepareToPlay` (count-in lost). Full suite
    `test cases: 637 | 636 passed | 1 skipped` (the skip is the worker test under `SKIP_PYTHON=1`),
    `swift-compat: all checks passed`; `[audio]` green in random order.
  * Deviations: `songTime` takes a render-clock sample (frames rendered by this engine since construction,
    `renderClock()`) instead of host time / `atClock:` seconds. The audible clock includes the limiter's 2 ms
    look-ahead (Swift offline: 0), so `metronomeBeat` right after `play()` clamps to the run's first frame.
    `setClickTrack`/`setTakes` validate before changing anything, so a rejected file keeps the previous
    lanes and playback (Swift dropped the click first). The master volume is applied after the stretcher
    (linear, same result). The stretched output is not bit-identical across device block sizes (Signalsmith
    schedules its analysis per call); the playhead is (tested).
  * Tests: `MetronomeTests.cpp` (ClickTrackTests + all MetronomePlaybackTests, plus exact click samples, a
    click across a write-chunk boundary, tempo-0 count-in, pause during a count-in, click lane in a loop),
    `PracticeTransportRateTests.cpp` (the five rate/pitch tests, `followsSampleRoundedSeeksPlaybackSpeedAndLoopWrap`,
    plus unity bypass, audible clock vs sound at 0.5–1.25×, device latency, speed change while playing, 44.1↔48 kHz
    devices, end of song while stretching, seek while stretching, no gap after start/seek),
    `TakePlaybackTests.cpp` (all five TakePlaybackTests plus loop + speed, rejected takes keep the old ones,
    volumes while playing, load() drops takes), `RealtimeClockTests.cpp` additions (no allocation while
    stretching / counting in / with click and take lanes, device restart at another rate during a count-in,
    block-size independent playhead while stretching, concurrent stress with speed/pitch/count-in).
  * Files outside the "Owns" list: `core/include/gc/audio/Lane.h` (comment), `tests/audio/TakePlaybackTests.cpp`,
    `RealtimeClockTests.cpp` additions, `core/src/audio/CMakeLists.txt`, `tests/audio/CMakeLists.txt`.
  * **For WP9:** feed `render()` from the device callback and call `setDeviceLatencyFrames(device output
    latency)`; any device rate works, but opening the device at the song's rate keeps unity playback
    bit-exact (and spares the stretcher). For take alignment use the engine's render clock as the capture
    clock (`TakeAlignment.startSample = renderClock()` at record start, `songTimeAtStart = songTime(startSample)`),
    `outputLatencySamples = device output latency + latencyFrames()` (the stretcher adds none), `rate = rate()`.
    WP13: create the click file with `SongAnalysis::clickGrid` + `ClickTrack::write` into `<name>.partial`
    then rename (as the Swift app), off the message thread; call `dispatchNotifications()` from the UI timer.
  * Goal: decision 13 and 20 on top of WP5a.
  * Inputs: WP4 Stretcher, WP6b CountIn/MetronomeBeat/ChordGuide.
  * Deliverables: stretcher stage after the submix (rate 0.5–1.5, ±12 st, `reset`/pre-roll on
    start/seek, re-anchoring on rate change), `audibleFrame`, `songTime(atSample:)` for take
    alignment, `metronomeBeat(for:)`, `chordGuide(for:)`, `lyricIndex`, count-in scheduling,
    `setClickTrack`, `setTakes`, `setTakeVolumes`, `core/audio/ClickTrack.*`.
  * Test spec: PracticeTransportTests (rate/pitch tests), MetronomeTests (player-level tests;
    the pure grid/`MetronomeBeat` tests belong to WP6b), TakeTests
    (`playsATakeInTimeWithTheSong`, `mutedTakeIsSilent`, `rejectsATakeOfTheWrongLength`,
    `mapsClockTimeToSongTime`, `reportsLooping`).
  * Owns: `app/core/*/audio/{PlaybackEngineStretch*,ClickTrack*}`, additions to `PlaybackEngine.*` (WP5a must be merged), `app/tests/audio/{Metronome,PracticeTransportRate}Tests.cpp`.
  * Size: ~2k lines.

- [x] **WP6a — Analysis estimators**
  * Done in one session. `SpectralFrames` (pffft ordered real FFT, magnitudes ×2/N, bin 0 = DC
    only), `TempoEstimator` (+ `OnsetEnvelope`, `autocorrelation`, `bestPhase`), `BeatTracker`,
    `Chromagram` (own header, also exposes the circular-mean `tuning`), `KeyEstimator`,
    `ChordEstimator` (84 templates, Viterbi, slash bass), `MeterEstimator` (+ `subdivide`),
    `AudioAnalyzer` (`rhythmStems`, `harmonyStems`, `analyze(std::map<StemKind, juce::File>, folder)`,
    chunked `mono` via `AudioFileIO::openReader`). All are structs with static functions, same
    constants and float/double precision as Swift; `max(by:)`/`firstIndex` → first maximum;
    Swift's stable sort → `std::stable_sort`.
  * Tests: AnalysisTests (tempo, key, chord, source, `AudioAnalyzerFileTests`, plus SpectralFrames
    scaling, Chromagram tuning, key on silence, `mono`), AdaptiveBeatTests (all 9, including the
    beat-map model tests WP6b had not ported; those pass on WP6b's code), ChordAccuracyTests (all),
    MeterEstimatorTests (estimator + audio tests of MeterTests.swift, plus `subdivide`). Shared
    signal generators in `tests/analysis/AnalysisSignals.h` copy the Swift formulas.
    Red/green: every estimator test was red against stubs except those asserting "no result"
    (silence, noise, short input), which pass on any stub by construction. Full suite
    `All tests passed (12645 assertions in 310 test cases)`, `swift-compat: all checks passed`.
  * Golden: `swift-compat generate` also writes `golden/analysis-estimates.json` (Swift tempo on two
    click tracks and a tempo-change stem, key + chords on a pad and on strummed sevenths with and
    without a grid, a 7/8 stem through `AudioAnalyzer`). `verify` does not byte-check it
    (Accelerate rounding may differ by CPU). The C++ test matches it with times/BPM ≤ 1e-3 s/0.01 and
    confidences ≤ 0.01; on macOS arm64 the observed deviation is 0 for times and BPM and 7e-6 for
    confidences, so no constant needed re-tuning.
  * Deviations: none in behaviour. `AudioAnalyzer::analyze` takes a `std::map`, so stems are
    summed in `StemKind` order (Swift: dictionary order; only float summation order differs).
    `SpectralFrames` needs frame sizes that are powers of two ≥ 32 (pffft). Test `writeTone`
    rounds the frame count (Swift truncates): at most one sample of difference.
    Waveform peak decimation is WP7, not here.
  * Files outside the "Owns" list, kept minimal: `core/src/analysis/CMakeLists.txt`,
    `tests/analysis/CMakeLists.txt`, `tests/analysis/AnalysisSignals.h`,
    `app/tools/swift-compat/Sources/swift-compat/main.swift` (analysis golden generator),
    `tests/fixtures/golden/analysis-estimates.json`.
  * For later WPs: run analysis off the message thread (it is synchronous and CPU-bound;
    no cancellation, as in Swift); `AudioAnalyzer::analyze` throws `std::runtime_error` for unreadable stems.
    Bump `SongAnalysis::currentVersion` only if an algorithm changes.
  * Goal: tempo, beats, key, chords, meter from audio, same algorithms and constants.
  * Inputs: `Analysis/{SpectralFrames,TempoEstimator,BeatTracker,KeyEstimator,ChordEstimator,MeterEstimator,AudioAnalyzer}.swift`; pffft scaling note §1.3.
  * Deliverables: `core/analysis/{SpectralFrames,TempoEstimator,BeatTracker,Chromagram,KeyEstimator,ChordEstimator,MeterEstimator,AudioAnalyzer}.*`.
  * Test spec: AnalysisTests, AdaptiveBeatTests, ChordAccuracyTests, ExtendedChordTests
    (estimation), MeterTests (estimator tests), SongAnalysisTests (`AudioAnalyzer.analyze`
    tests). ChordBenchmarkTests is **not ported** (needs the macOS General MIDI DLS bank;
    the Swift benchmark stays the reference).
  * Owns: the files above, `app/tests/analysis/{Analysis,AdaptiveBeat,ChordAccuracy,MeterEstimator}Tests.cpp`.
  * Size: ~2.8k lines (split into two sessions if needed: Tempo+Beat / Key+Chord+Meter).

- [x] **WP6b — Musical model logic**
  * Done. `SongAnalysis` members (declared in `SongAnalysis.h`, defined in `SongAnalysisLogic.cpp`):
    `meter()`, `beatsPerBar()`/`setBeatsPerBar`, `clickDivision()`, `clickOffset()`, `bpm()`,
    `firstBeat()`, `beatMap()`, `key()`, `clickPeriod()`, `restoreCorrections`, `setFixedTempo`,
    `resetCorrections`, `setBeatOne`, `beatTimes`, `clickGrid` (→ `ClickGrid {beats, downbeats, groups}`),
    `clickTrackFileName`, `chord`, `practiceBPM`, `nextChord`, `nextEntry` (→ `UpcomingChord`);
    free functions `gc::isUncertain(segment)`, `gc::metronomeBeat(analysis, time, rate)`,
    `gc::chordGuide(analysis, time, ChordGuideOptions{loop, rate, transpose, leadIn, justStarted})`,
    `gc::guitarShape(chord)` (`GuitarShape::barre` is a `StringRange {lower, upper}`);
    `gc::CountIn` in `analysis/CountIn.h` (`frames` returns `int64_t`), `gc::TapTempo`.
    Red/green: every new test was red against stubs (32 of 44 analysis cases failing), then green;
    full suite `All tests passed (11747 assertions in 159 test cases)`, `swift-compat: all checks passed`.
  * Click names: swift-compat now also writes `golden/click-names.json` (13 analyses covering
    overrides, a wrapped negative first beat, beat maps with/without shift, meters, divisions 0–3,
    a non-ASCII folder, bpm 0, a 15-digit hash). `SongAnalysisTests` checks bpm, firstBeat,
    clickDivision, clickOffset and the file name exactly. `%.4f` is `snprintf` with any `,` mapped
    to `.` (immune to `LC_NUMERIC`); doubles hash through `std::bit_cast`.
  * Deviations: `BeatMap` is a non-owning view (`std::span`) of `detectedBeats` (no copy per
    playhead query); `CountIn` keeps its own copy of the beat times. `metronomeBeat`, `chordGuide`
    and `guitarShape` are free functions instead of Swift extension methods. Already ported by WP1,
    so not repeated: AppLanguageTests Greek names (`MusicTheoryTests.cpp`) and
    `draggingLoopHandlesClampsToSongAndKeepsOppositeEnd` (`LoopRegionTests.cpp`). The songbook line
    of `guideAndLyricsTransposeBothNotes` moves to the lyrics WP. The pure assertions of the
    player-level MetronomePlaybackTests (irregular grid, loop-entry count-in tempo, compound
    count-in) are in `MetronomeModelTests.cpp`; a few extra edge tests were added (TapTempo window
    and backwards clock, `setBeatsPerBar`, `MetronomeBeat` guards, `justStarted`).
  * Files outside the "Owns" list, kept minimal: `SongAnalysis.h` (declarations),
    `core/src/analysis/CMakeLists.txt`, `tests/analysis/CMakeLists.txt`,
    `app/tools/swift-compat/Sources/swift-compat/main.swift` (click-name generator).
  * For later WPs: `ClickTrack` (audio) is still WP5b; use `CountIn::starting(time)` at play/seek
    so the count-in takes the loop-entry tempo of a beat map. `BeatMap` must not outlive the
    `SongAnalysis` it came from.
  * Goal: everything that turns a stored analysis into grids, guides and shapes.
  * Inputs: `Analysis/{SongAnalysis,BeatMap,MetronomeBeat,ChordGuide,GuitarShape,TapTempo}.swift`, `Audio/ClickTrack.swift` (`CountIn`).
  * Deliverables: `core/analysis/{SongAnalysisLogic,BeatMap,MetronomeBeat,ChordGuide,GuitarShape,TapTempo,CountIn}.*` (click file name hash byte-identical; golden list of names computed by swift-compat).
  * Test spec: SongAnalysisTests (non-audio), ChordGuideTests, ExtendedChordTests (shapes),
    MeterTests (model tests), MetronomeTests (pure `MetronomeBeat`/grid tests),
    PracticeExperienceTests `practiceTempoAndChordFollowCorrectionsAndLoop`,
    `draggingLoopHandlesClampsToSongAndKeepsOppositeEnd`, AppLanguageTests (Greek chord names).
  * Owns: the files above, `app/tests/analysis/{SongAnalysis,ChordGuide,ExtendedChord,MeterModel,MetronomeModel}Tests.cpp`.
  * Size: ~2k lines.

- [x] **WP7 — Offline processing and export**
  * Done (branch `feature/juce-port-wp7`). API: `gc::audio::VocalLeveler::render(in, out)` (float WAV, same
    rate/channels/length; matches `LibraryManager::VocalRenderer`), `gc::leveledVocals(library, song)`
    (`library/LeveledVocals.*`, passes `VocalLeveler::render` to WP2's `LibraryManager::leveledVocals`),
    `gc::audio::BackingStabilizer::{processedStems(stems, cancel*), gains}` (`MismatchedStemsError`,
    `ProcessingCancelled`), `gc::audio::Waveform::peaks` (files or open readers, e.g. `DecodedAudio::reader()`),
    `gc::ExportSelection` (`currentMix()/vocalsOnly()/withoutVocals()/stem(kind)`, `mixer`, `fileName`),
    `gc::ExportFormat` (`export/ExportFormat.h`: `fileExtension`, `needsExternalEncoder`),
    `gc::MixdownExporter::exportMix(stems, mixer, destination, ExportOptions{format, rate, pitchSemitones,
    encoder argv prefix, scratchDirectory, cancel*})` → `ExportReport{sourcePeak, normalizationGain}` or
    `ExportError{kind, detail}` (`what()` = Swift text), `gc::TimePitchRenderer::process` (WP4's
    `Stretcher::processFile`) and `gc::MultitrackPlayerLimits` (rate 0.5…1.5, pitch ±12; WP5b can reuse them).
    Red/green: 39 of 44 new cases failed against stubs (the 5 passing were empty-result/negative checks a stub
    satisfies trivially: short gain curve, no-vocals passthrough, zero bins, an empty "all gains are 1" loop,
    `ExportSelection` equality defined inline in the header), then green; full suite
    `test cases: 429 | 428 passed | 1 skipped` / `assertions: 13211 | 13211 passed` (the skip is the Python
    worker integration test under `SKIP_PYTHON=1`), `swift-compat: all checks passed`.
  * Export (decision 11): pass 1 measures the stereo mix peak, pass 2 writes with one static gain
    `min(1, 0.98/peak)`; WAV/FLAC are 24-bit integer; with speed/pitch the mix goes at unity into a float WAV
    scratch file, is stretched once (clamped to the player's range) and copied with the static gain. MP3
    (decision 18): 24-bit WAV intermediate → FFmpeg via `process::run` with the Swift argv (`-nostdin -hide_banner
    -v error -y -i <wav> -codec:a libmp3lame -b:a 320k -f mp3 <out>`), empty environment (+`SYSTEMROOT`/`WINDIR`
    on Windows); the caller passes `ToolLocator::ffmpeg()` as the argv prefix. Scratch files live in
    `<temp>/gc-export-<uuid>/` and are always removed.
  * Deviations: the C++ entry point is `exportMix` (`export` is a keyword). The encoder is an argv prefix (as in
    WP4's `DecoderOptions`) so tests run a stand-in FFmpeg Python script on every OS; `encoderMissing` keeps the
    Swift text on macOS and says "Install FFmpeg and try again." elsewhere (decision 0.4). Exports render into a hidden
    `.<name>.partial-<uuid>` file next to the destination (FFmpeg writes the MP3 there too) and replace the
    destination atomically (`File::replaceFileIn`: rename on POSIX, `ReplaceFile` on Windows) only on success;
    a failed or cancelled export removes only that file, so an existing destination stays byte-identical
    (Swift wrote the destination directly and could leave it half-written). Tested for cancel (plain and
    stretched) and for failing/unstartable encoders, with no leftovers. New `ExportError::Kind::cancelled` and optional
    cancel tokens (exporter, stabilizer). The stabilizer throws `MismatchedStemsError` instead of Swift's
    `PlayerError.mismatchedStems`, checks rate + channel count + length (Swift: `AVAudioFormat` equality) and
    computes powers in double (vDSP: float). Tests: Swift `writeTone` generators use Float math; the C++ ones use
    double; the hiss test uses a seeded `std::mt19937`. Extra tests: pan balance law with a mono stem, mismatched
    lengths/rates, single-stem and backing exports, clamped speed/pitch, the stretched static gain, FLAC bit
    depth, MP3 argv verbatim (a file name with `; $( ) & '`), failing/unstartable encoders, leveler on silence
    and unreadable input, waveform of mono/shorter files, a cancelled stabilizer leaves no folder.
  * WP4's FFmpeg reproc helper in `AudioDecoders.cpp` (`runTool` + `keepFileLimitSpawnable`) now runs through
    `process::run` (ChildProcess caps the descriptor limit itself); a watchdog thread keeps the 15-minute
    deadline. One characterization test added (`an FFmpeg that cannot start makes the file unreadable`).
  * Files outside the "Owns" list, kept minimal: `core/src/{audio,library}/CMakeLists.txt` and
    `tests/{audio,library}/CMakeLists.txt` (one line each), `tests/library/LeveledVocalsTests.cpp` (the three
    Swift leveled-vocals tests with the real leveler, plus an unreadable stem), `core/src/import/AudioDecoders.cpp`
    and `tests/import/AudioDecodersTests.cpp` (the switch above). Test helpers: `tests/export/ExportTestSupport.h`
    (`audioLevelDB`, `audioPeak(file)`, `fileBytes`, `sine`).
  * For later WPs: WP13's app controller should call `leveledVocals` and `BackingStabilizer::processedStems` on a
    worker thread (both block, both cache on disk) and pass `ExportSelection::mixer(current)` to `exportMix`;
    the playback engine plays `processedStems` when `mixer.stabilizeBacking` and the leveled vocals when
    `mixer.vocalLeveling`. `Waveform::peaks` on an M4A source needs a `DecodedAudio` reader (Linux/Windows).
  * Goal: vocal leveling, backing stabilizer, waveform, mixdown and export.
  * Inputs: `Audio/{VocalLeveler,BackingStabilizer,Waveform}.swift`, `Export/*.swift`, WP4 Stretcher, WP3 ChildProcess.
  * Deliverables: `core/audio/{VocalLeveler,BackingStabilizer,Waveform}.*`,
    `core/export/{ExportSelection,MixdownExporter,TimePitchRenderer}.*`,
    `LibraryManager::leveledVocals` implementation (file in `core/library/LeveledVocals.cpp`).
  * Test spec: VocalLevelerTests, BackingStabilizerTests, MixdownExporterTests,
    ExportOptionsTests (MP3 tests use a stand-in "ffmpeg" Python script), SavedMixTests
    (`ExportSelectionTests`), LibraryManagerTests (3 leveled-vocals tests), `WaveformTests`.
  * Owns: the files above, `app/tests/{export,audio/{VocalLeveler,BackingStabilizer,Waveform}Tests.cpp}`.
  * Size: ~2.2k lines.

- [x] **WP8 — Studio core: rig DSP, tuner, takes**
  * Done. API (namespace `gc::studio`): `PitchDetector::detect(samples, count, sr)` →
    `std::optional<DetectedPitch>`; `TunerReading(frequency, reference)` (`noteName`, `octave`,
    `nearestStandardString`, `minReference/maxReference` 430/450 + `clampReference`);
    `TunerStream(sr, window, hop).feed(samples, count)` → `std::vector<Update>` (ring buffer, allocates:
    run it off the audio thread behind WP9's FIFO). `TakeAlignment{sampleRate, startSample,
    songTimeAtStart, rate, inputLatencySamples, outputLatencySamples, userCorrectionSeconds}.songStart(firstCaptureSample)`
    = decision 22 in capture-clock samples. `TakeRecorder(file, sr, fifoFrames = 4 s)`:
    `append(channels, numChannels, frames, captureSample)` (audio thread: mono mixdown into a
    `juce::AbstractFifo`, no locks/allocations), writer `std::thread` polls every 10 ms into a float
    WAV, `finish()` → `RawTake{file, firstCaptureSample, frames, sampleRate, droppedFrames}` or
    `TakeError(empty)`. `TakeRenderer::render(raw, songStart, rate, semitones, songFrames, songSr, dst)`
    → `SongRange{start, end}` (Stretcher::processFile(1/rate, −semitones) → mono → windowed-sinc
    resample with its 100-sample latency removed → place/pad → 24-bit `.<name>.partial` → rename).
    `TakeError{empty|outsideSong|conversionFailed}` (Swift messages). `RigChain`: `prepare(sr, maxBlock)`,
    `setSettings` (clamped, lock-free handoff via atomics + version counter, smoothed gains),
    `process(input, RigBuffers{dry, capture[2], monitor[2]}, frames)` (never locks/allocates; own RBJ
    biquads instead of `juce::dsp::IIR::Coefficients`, which allocate), `setInsert(RigInsert*)` — the
    plug-in slot interface for WP9 (`prepare`, in-place stereo `process`, `latencySamples`),
    `latencySamples()`, `reset()`, `renderOffline(pull, seconds)` test hook. `InputSession` (port of
    GuitarInputSession) over a `SessionInput` interface (`start/stop/detachCapture/detachTuner`):
    `beginOpen` → token, `completeOpen(token, prepared)` / `failOpen(token)`, synchronous `open`,
    `endTake`, `close`.
    Red/green: every unit was red against stubs first (tuner 6/8 cases failing, alignment 3/3,
    recorder 4/5, renderer 5/5, rig 13/13 incl. a crash on the stub's empty buffers, input session 5/6);
    vacuous greens against stubs were only "no pitch" and "stop while waiting" cases. Mutation: without
    the resampler latency compensation the sample-accuracy test fails by 96 samples. Full suite:
    `All tests passed (12394 assertions in 300 test cases)`, `swift-compat: all checks passed`;
    `[studio]` 20× in random order green.
  * Deviations: `presetTracksEditsAndKeepsInputAndListeningLevel` and `recordingAvailabilityExplainsLoop`
    were already ported by WP1 (`RigSettingsTests.cpp`, `PracticeSessionStateTests.cpp`); not duplicated.
    The 75 % / −2 st synthetic-capture test (ROADMAP Phase 4) is new: it measures the onset at half the
    burst's RMS (0.2) and requires ≤ 3 ms — Signalsmith smears a faint pre-echo ~15 ms ahead of a
    transient, which the Swift tests' 0.05 RMS threshold picks up (5.7 ms early; the half-amplitude
    crossing is 0.07 ms from the target). The ported parametrised placement test keeps 0.05 / 20 ms.
    Extra tests: ±1 cent on the synthetic strings, A4 430/450 references, tuner window too short,
    output volume vs capture, bass/mid bands, reverb tail, live settings change, clamping, insert slot,
    recorder FIFO ordering from another thread, appends after finish, renderer 24-bit/partial/replace,
    second/stale InputSession requests. Rig sound: cubic soft clipper `1.5(u − u³/3)`, `juce::Reverb`
    (room 0.5, damping 0.5, width 1, gains 1−mix / mix), delay with 6 kHz one-pole on the repeats; the
    built-in chain is mono up to the reverb. `TakeRenderer` rate/semitones are `double` (Swift `Float`).
    Swift `onCapture/onDryInput` callbacks became the `RigBuffers` outputs; `GuitarRig.monitoringLatency`
    / `inputLatency` and device setup stay with WP9.
  * For WP9: feed `RigChain::process` per device block, pass `capture` to `TakeRecorder::append` with
    the device sample counter, and `dry` through a FIFO to a `TunerStream` off the audio thread. Swap
    inserts so the old one outlives the block that last used it. `TakeAlignment.outputLatencySamples`
    must include the player's stretcher latency. For WP17: `StudioController` combines InputSession,
    TakeAlignment (latencyNudgeMS/1000 as the user correction) and TakeRenderer like StudioModel.
  * Goal: everything for the guitar studio that needs no device or plug-in.
  * Inputs: `Studio/{GuitarRig(DSP),PitchDetector,Takes,GuitarInputSession}.swift`, decisions 21–23, WP4 Stretcher.
    Alignment math is a pure function here; WP5b's `songTime(atSample:)` and WP9's AudioHost use it.
  * Deliverables: `core/studio/{RigChain,PitchDetector,TakeRecorder,TakeRenderer,InputSession,TakeAlignment}.*`
    (RigChain has an offline-input test hook like `GuitarRig(offlineInput:)`; TakeRecorder writes
    through a lock-free FIFO and a writer thread; TakeRenderer = Stretcher 1/rate & −semitones →
    resample → pad → 24-bit mono partial → rename).
  * Test spec: GuitarRigTests (all except `insertsAnAudioUnitPlugin`), TunerTests, TakeTests
    (renderer/recorder/alignment: the parametrised alignment test, `takeEntirelyOutsideTheSongIsRejected`,
    `writesMonoAndRemembersTheFirstTimestamp`, `emptyRecordingThrows`), GuitarInputSessionTests,
    StudioExperienceTests `presetTracksEditsAndKeepsInputAndListeningLevel`,
    PracticeExperienceTests `recordingAvailabilityExplainsLoop`.
  * Owns: `app/core/*/studio/**` (except RigSettings), `app/tests/studio/**`.
  * Size: ~2.2k lines.

- [x] **WP9 — Hosting: audio device, plug-ins**
  * Done (branch `feature/juce-port-wp9`). API (namespace `gc::hosting`):
    `AudioHost(PlaybackEngine&, deviceTypes = platform)` — owns the `juce::AudioDeviceManager`
    (`deviceManager()` for WP17's `AudioDeviceSelectorComponent`), a `RigChain` (`rig()`) and a `PluginSlot`
    (`pluginSlot()`, installed as the rig's insert). `open(savedStateXml)` / `close()` / `stateXml()` (the
    `audioDevice` setting), `setDeviceType`, `setOutputDevice`, `setInput(name, channel)` (empty = default
    input; channel clamped), `setInputEnabled`, `setBufferSize` / `setSampleRate` (nearest offered),
    `applyRigSettings` (effects + `inputDeviceName`/`inputChannel`/`bufferFrames`), `status()` (type, devices,
    active input channel, rates/sizes, latencies), `latency()` (`monitoringSeconds()` = input + output + 2 ×
    buffer + plug-in, Swift's formula; `inputSeconds()`), `setTunerEnabled` + `pollTuner()` (UI timer),
    `captureClock()`, `takeAlignment(userCorrection)` → `optional<TakeAlignment>` (nullopt while stopped),
    `attachRecorder(shared_ptr<TakeRecorder>)` / `detachRecorder()` (returns it once the audio thread is done:
    then call `finish()`), `makeSessionInput()` (a `studio::SessionInput`: start = input + tuner on, stop = both
    off + recorder detached). `DeviceList::{inputs, input(name), defaultInputName}` + `InputDevice{typeName,
    name, inputChannels, channelLabels()}`. `PluginCatalog(cacheFile, scannerExe = this executable)`:
    `formats()`, `scan(format, searchPath, progress, shouldContinue)` (background thread), `scanFile`,
    `effects()`, `blacklist()`/`clearBlacklist()`, `reference(desc)` ↔ `find(PluginReference)`,
    `audioUnitTriple(desc)` ↔ `find(AudioUnitTriple)` (Swift `plugin` setting), `createInstance` (message
    thread), `formatManager()`/`knownPlugins()` for a `PluginListComponent`. `PluginSlot`: `load(instance)`
    (stereo, else mono, else mono→stereo layout; false if none), `clear()`, `instance()` (editor:
    `createEditorIfNeeded()`), `latencySamples()`. `PluginScanProcess::{runChild(args), scan(...)}` and
    `OutOfProcessScanner` (a `KnownPluginList::CustomScanner`). `AudioThreadHandoff<T>`: the swap primitive.
  * Design: one callback (decision 21 re-decided): per chunk (≤ prepared block) the capture clock is
    `player.renderClock()` read *before* `player.render`, so the input block and the output rendered in the
    same callback share one sample (tested: a clock read after rendering is off by one block); the rig
    processes input channel 0 (exactly one device input channel is opened: the chosen one), the monitor is
    added to the player's stereo output (mono outputs get the average, extra channels silence), capture goes
    to the recorder, dry goes through an `AbstractFifo` (2^18 samples, allocated once; overflow drops) to a
    `TunerStream` rebuilt on the message thread when the rate changes. `audioDeviceAboutToStart` prepares the
    player (`prepareToPlay` + `setDeviceLatencyFrames(output latency)`, tested through the audible clock) and
    the rig (which prepares the slot); `audioDeviceStopped` releases the player, which keeps its position.
    The input stays closed until `setInputEnabled(true)` (privacy, and the player works without any input);
    enabling it restarts the device (position kept, tested). Swaps (plug-in instance, recorder) go through
    `AudioThreadHandoff`: the audio thread counts blocks entered/exited around one atomic load; `exchange`
    publishes, then waits (≤ one block, 2 s timeout → parked, freed with the handoff) until every block that
    started before the swap finished, so old instances die on the message thread and never under a running
    block. The slot calls `processBlock` under a *try*-lock of the plug-in's callback lock (dry signal when
    busy, silence while suspended).
  * **Clock drift (decision 21):** with separate physical input and output devices JUCE drives both from one
    callback without resampling; long takes drift with the two clocks and the device may glitch. Documented in
    `AudioHost.h`; recommend one interface (§6 #7). No drift compensation.
  * Red/green: against stubs 20 of 25 runnable cases failed (then a stub crashed the run); the handoff
    tests were red against an `exchange` that does not wait (3 failures, incl. the concurrent-swap probe).
    Mutations caught: device latency not passed to the player (audible clock test), capture clock read after
    rendering (take test: 768 vs 640). Full suite `test cases: 672 | 671 passed | 1 skipped` (skip = worker
    test under `SKIP_PYTHON=1`), `swift-compat: all checks passed`; `[hosting]` 10× in random order green
    (37 cases, ~5 s; the child-process scans dominate).
  * Tests: `AudioHostTests.cpp` (no-input playback, rig mixed into the output, channel choice/clamp/monitoring,
    device restart keeps the position, buffer sizes snap, latency figures, take alignment, takes stamped with
    the capture clock, tuner off the audio thread, plug-in loaded while running, state save/restore, rig
    settings, session input, audible clock includes device latency) driven through the real
    `AudioDeviceManager` by `TestAudioDevice.h` (a manual `AudioIODeviceType`: one output, inputs "GC Test
    Input" 2 ch / "GC Test Mic" 1 ch, latencies 32/64, rates 44.1/48 k, sizes 64–512; `pump()` runs callbacks
    synchronously), `AudioDevicesTests.cpp` (Swift port; the real-device case SKIPs without inputs),
    `PluginSlotTests.cpp`, `PluginCatalogTests.cpp`, `AudioThreadHandoffTests.cpp`, `GuitarRigPluginTests.cpp`
    (`insertsAnAudioUnitPlugin`: AULowpass at 500 Hz < −20 dB at 8 kHz on macOS; gc_test_plugin −6.02 dB
    everywhere). `gc_plugin_scan_helper` (tests only) stands in for the app as the scanner and crashes/hangs on
    identifiers containing `crash-me`/`hang-me`.
  * Deviations: the scan command line has a 4th argument, the result file (`--gc-scan-plugin <format> <id>
    <result.xml>`), so plug-ins printing to stdout cannot corrupt the result. "Latency figure" = reported
    device/plug-in latencies (Swift's `monitoringLatency`), not a loopback measurement. Readers of
    `AudioThreadHandoff` must not overlap (one audio thread). No AUv3 / async-only plug-ins
    (`PluginDirectoryScanner` without async instantiation; the child scans synchronously). Plug-ins still run
    in process (§6 #8). Real-device behaviour (CoreAudio/WASAPI/ALSA latencies, aggregate devices) is
    untested in CI.
  * **For WP13/WP17:** the app must handle the scan command before anything else:
    `GuitarCompanionApplication::moreThanOneInstanceAllowed()` currently returns false — a scan child would be
    forwarded to the running app and quit; return true (at least when the command line contains
    `PluginScanProcess::flag`), and in `initialise` call `PluginScanProcess::runChild(getCommandLineParameterArray())`;
    when it returns a code, `setApplicationReturnValue(code); quit();` without creating windows. Create the
    `AudioHost` after the `PlaybackEngine` and destroy it first; call `open(settings.audioDevice)` and save
    `stateXml()` back; call `pollTuner()` and `player.dispatchNotifications()` from the UI timer; run
    `PluginCatalog::scan` on a background thread; create instances with `createInstance` on the message thread
    and `pluginSlot().load(...)`; persist `PluginCatalog::reference(desc)` as `pluginID` (and look up the Swift
    `plugin` triple with `find(AudioUnitTriple)` on macOS). StudioController: `InputSession` with
    `makeSessionInput()`, `takeAlignment(latencyNudgeMS / 1000)` at record start, `attachRecorder` /
    `detachRecorder` → `finish()` → `TakeRenderer`. Open the device at the song's rate (`setSampleRate`) to keep
    unity playback bit-exact.
  * Goal: real-time I/O and third-party effects.
  * Inputs: decision 21 re-decision; `Studio/{GuitarRig(plug-in/device),AudioDevices}.swift`.
  * Deliverables: `hosting/{AudioHost,DeviceList,PluginCatalog,PluginSlot,PluginScanProcess}.*`.
    AudioHost owns one AudioDeviceManager and one callback that renders PlaybackEngine plus
    RigChain plus PluginSlot and feeds TakeRecorder and the tuner FIFO. It also sets the
    input channel, buffer size and latency figures. PluginCatalog scans VST3 (all OSes),
    AU (macOS) and LV2 (Linux). Scanning runs in a child process of the app binary
    (`--gc-scan-plugin <format> <id>`), so a crashing plug-in cannot take the app down,
    and results are cached in `<root>/plugins.xml`. PluginSlot hot-swaps the instance
    without blocking the audio thread.
  * Test spec: GuitarRigTests `insertsAnAudioUnitPlugin` (macOS: Apple's built-in AUDelay; all
    OSes: `gc_test_plugin` VST3), AudioDevicesTests (skip when there are no devices), new
    `AudioHostTests` with JUCE's dummy/offline device: player plays with 0 input channels;
    the rig is mixed into the output; device restart keeps the position.
  * Owns: `app/hosting/**`, `app/tests/hosting/**`.
  * Size: ~2k lines.

- [x] **WP10 — Web import, lyrics services, transcription grouping**
  * Done. API: `gc::Lyrics` (`analysis/Lyrics.h`: `Lyrics(source)`, `lines()`, `isSynced()`,
    `index(time)`, `songbook(chords, duration, transpose)`, `Lyrics::read(file)` → UTF-8 text ≤ 1 MiB
    or `LyricsReadError`); `gc::transcribedLyrics(words, duration)` (`analysis/Transcription.h`, Swift
    `Lyrics.transcribed`) throwing `TranscriptionError{unavailable|noWords}`; `gc::TranscribedWord` and
    `gc::transcriptionLanguages` alias the WP3 `gc::worker` ones. `gc::LyricsSearch(transport, appVersion,
    clock, jitter)` with `static request(title, artist, version)` → `LyricsRequest{url, headers,
    timeoutMs}`, `static matches(body, duration)`, `search(...)` throwing `LyricsSearchError{throttled|
    unavailable}`; `LyricsSearch::httpTransport()` is the JUCE `URL` transport (never used in tests).
    `gc::URLDownloader(toolArgvPrefix, workDirectory)`: `validate(text)` → `WebAddress{text, scheme,
    host}` (host for the title fallback), `arguments(address, template)` (Swift argv verbatim),
    `download(address, DownloadPermission::confirmedByUser, &cancelToken)` → `Download{file, metadata,
    thumbnail}` via `process::run` (argv only, stdin closed, environment = fixed tool dirs as PATH +
    HOME=work folder + LANG; Windows adds SYSTEMROOT/WINDIR, USERPROFILE/APPDATA/TEMP=work folder and
    `PYTHONUTF8=1`).
  * Deviations: the download API takes an explicit `DownloadPermission` (`notConfirmed` throws
    `URLDownloadError::notConfirmed` before anything runs; the GUI asks the user, decision 27) and a
    `CancelToken` (`URLDownloadError::cancelled` instead of `CancellationError`). The reported file must
    be absolute, a regular file, and strictly inside the work folder after resolving every symlink
    (`std::filesystem::canonical`); the thumbnail gets the same check (Swift only checked the file).
    The tool is an argv prefix like WP4's FFmpeg (tests run a Python stand-in via `TestPython.h` on
    every OS). LRCLIB: transport failures, non-200 statuses and malformed JSON all become
    `unavailable` (Swift rethrew URLSession/decoding errors); the throttle uses an injected steady
    clock and jitter; `Retry-After` is capped at one day; the User-Agent version is a constructor
    argument (`0.1.0` default; the GUI passes `JUCE_APPLICATION_VERSION_STRING`). Lyrics: Swift
    character-level details are approximated by code points (newline set incl. CR LF as one break,
    `.whitespaces` = Zs + tab, `isWhitespace` = White_Space); the 42-character phrase limit counts
    grapheme clusters (utf8proc), like Swift `String.count`.
  * Tests: LyricsTests (incl. the songbook half of `guideAndLyricsTransposeBothNotes` and the
    LibraryStore round trip), TranscriptionTests, LyricsSearchTests (fake transport: request
    building, ranking, throttling, 429/Retry-After, errors), URLDownloaderTests (stand-in, confirmation,
    minimal environment, `..`/symlink/relative/missing paths, thumbnail symlink, tool error, cancel).
    Not ported here: `followsSampleRoundedSeeksPlaybackSpeedAndLoopWrap` (needs the multitrack player:
    playback WP), the worker parts of TranscriptionTests (WP3 `WorkerClientTests`) and
    `findsTheToolOnlyInStandardLocations` (WP3 `ToolLocatorTests`).
  * Inputs: `Import/{URLDownloader,LyricsSearch}.swift`, `Domain/{Lyrics,Transcription}.swift`.
  * Deliverables: `core/import/{URLDownloader,LyricsSearch}.*`, `core/analysis/{Lyrics,Transcription}.*`.
  * Test spec: URLDownloaderTests (stand-in executable as a Python script with a platform
    launcher), LyricsTests, TranscriptionTests. LRCLIB network calls are never made in tests
    (request building and response parsing only).
  * Owns: the files above, `app/tests/{import/{URLDownloader,LyricsSearch}Tests.cpp,analysis/{Lyrics,Transcription}Tests.cpp}`.
  * Size: ~1.5k lines.

- [x] **WP11a — Worker: backend abstraction, per-backend catalog, protocol fields**
  * Goal: make the worker start and answer `hello`/`list_models` on all OSes without MLX.
  * Deliverables: `gc_worker/backends.py` (select by flag/platform), `catalog.py` per backend,
    `server.py`/`__main__.py` changes of §2.3, MLX import probe moved into `mlx_backend.py`,
    a fake backend for tests. AGENTS.md gets a new rule (proposed wording): "Only
    `worker/gc_worker/torch_backend.py` may import `audio_separator`; `torch` is imported at
    module level only there. MLX-only modules (`mlx_backend.py`, `transcription.py`) are
    imported lazily so the worker starts on Windows and Linux."
  * Test spec: existing pytest suite stays green; new tests for flags, `hello` fields,
    transcription capability, per-backend catalog, worker start without `mlx` installed
    (import blocker fixture). Swift WorkerProtocolTests remain valid (fields are additive).
  * Owns: `worker/gc_worker/{__main__,server,catalog,backends,engine}.py`, `worker/tests/**`, `AGENTS.md` (one rule).
  * Size: ~800 lines.
  * Done (branch `feature/juce-port-wp11a`). Backend module contract for WP11b:
    `gc_worker/<name>_backend.py` exposes `probe(device) -> BackendStatus` (never raises; reports
    `devices`, chosen `device`, `capabilities`, `separator_version`, `error`) and
    `create(model_dir, status) -> Backend` (`name`, `device`, `capabilities`, `load`, `unload`,
    `separate`, `decode_mix`). `backends.select()` imports modules lazily; a missing module
    (`torch_backend.py` today) is reported as unavailable. Deviations:
    - AGENTS.md rule **not added** (AGENTS.md was owned by a concurrent agent); the orchestrator
      adds the proposed wording.
    - `TORCH_CATALOG` in `catalog.py` holds provisional twins (`bs-roformer-sw`,
      `bs-roformer-sw-vocals`, `htdemucs`, `htdemucs-ft`) whose filenames and `installed_globs`
      are **unverified**; WP11b must verify and edit them in `catalog.py` (add it to WP11b's Owns).
      A test enforces that a shared id has identical stems/mode/mixdowns.
    - New error code `transcription_unsupported` (server refuses `transcribe` without the
      capability, no `accepted`). With no available backend, `hello` reports the preferred
      backend with `device: unavailable` + `startup_error`, all models `available: false`.
    - MLX device names stay MLX's own (`gpu:0`, `cpu:0`); `--device cpu` on MLX sets the
      process-wide default device. `mlx_device` is `unavailable` on non-MLX backends.
    - No shared fake-backend module: tests use per-file fakes plus the production
      `UnavailableBackend`; "start without MLX" is tested with a subprocess import blocker.
    - `pyproject.toml` untouched (WP11b): `mlx-audio*` are still unconditional deps, so
      `uv sync` on Windows/Linux needs WP11b's markers.

- [x] **WP11b — Worker: torch backend (python-audio-separator, CPU/CUDA)**
  * Goal: separation on Windows/Linux (and optionally macOS CPU) with the same contract.
  * First step: install python-audio-separator into `worker/.venv` (extra `torch-cpu`) and
    verify against it: `Separator` constructor arguments (model dir, output dir,
    output format, `normalization_threshold`), `load_model`, `separate` (custom output names),
    which modules run tqdm loops, which catalog files correspond to ZFTurbo vocals v1,
    BS-Roformer-SW, HT-Demucs/FT, Kim vocals and Becruily guitar. It is **not installed
    today** (checked: `worker/.venv` contains mlx*, torch 2.15.0 and demucs 4.1.0, but no
    `audio_separator`).
  * Deliverables: `torch_backend.py`, `pyproject.toml` extras/markers/indices + `uv.lock`,
    `scripts/setup-worker.sh` gets `--backend torch-cpu|torch-cuda` (no longer requires
    arm64 for torch) plus a `setup-worker.ps1` equivalent for Windows, and
    `test_integration_torch.py` (marker `integration_torch`, CPU, synthetic 10 s clip,
    asserts the stem set, equal lengths and sample rates, and cancellation cleanup).
  * Test spec: test_engine/test_studio with the torch fake; integration on CPU in an opt-in CI
    job (`GC_TORCH_INTEGRATION=1`, cached models).
  * Owns: `worker/gc_worker/torch_backend.py`, `worker/pyproject.toml`, `worker/uv.lock`, `scripts/setup-worker.*`, `worker/tests/test_*torch*.py`.
  * Size: ~1k lines + verification notes.
  * Done (branch `feature/juce-port-wp11b`). Verified in `worker/.venv` against
    audio-separator 0.49.1 / torch 2.16.0 / transformers 5.27.1; details in
    `docs/WORKER_PROTOCOL.md` → "PyTorch backend". Deviations:
    - `scripts/setup-worker.sh`/`.ps1` **not changed** (outside this WP's allowed files);
      the commands are `uv sync --locked --extra torch-cpu|torch-cuda`. WP20 (or the
      orchestrator) wires them in.
    - Extras `torch-cpu` and `torch-cuda` (conflicting) resolve in one universal lock;
      CUDA wheels come from the **cu132** index (cu128 stops at torch 2.11, audio-separator
      needs ≥ 2.13 on macOS). torchvision (pulled in by onnx2torch) is pinned to the same
      PyTorch index; audio-separator's undeclared `audioread` import is a direct dep.
    - The worker decodes input with librosa and calls `Separator.separate_numpy`, then
      writes stems itself: torch outputs are always stereo 44.1 kHz float32 WAV (MLX
      non-Studio outputs keep the source sample format). FFmpeg is only needed for inputs
      libsndfile cannot decode (M4A/AAC); MP3 decodes without it (checked).
    - Catalog: ZFTurbo vocals v1 and `studio-band6` are **not** offered on torch (ZFTurbo
      is not in the library list; Becruily guitar fails to load because 0.49.1's MelBand
      mask estimator ignores `mlp_expansion_factor`). `studio-vocals` and `studio-band4`
      are offered and were run for real on CPU (reconstruction error 1.5e-11).
    - Transcription: `openai/whisper-small` (pinned revision) through the transformers
      ASR pipeline (`whisper_transcription.py`, capability `transcription` when
      transformers is installed). Same word contract as MLX; Greek quality is lower than
      Cohere's.
    - Integration test: `pytest -m integration_torch` (no `GC_TORCH_INTEGRATION`
      variable; `GC_TEST_MODEL_DIR` reuses a model cache like the MLX test).

- [x] **WP12 — GUI foundation: app, windows, theme, localisation, settings, commands**
  * Done. Red/green per behaviour (stubs first: localisation 26/28 assertions failing, settings
    10/11 cases, theme 5/5, commands 10/11, shell+snapshot 9/9), then green; full suite
    `All tests passed (3443 assertions in 166 test cases)`, localisation check and swift-compat pass.
  * Localisation: `gc::Localization` (`support/Localization.h`; `Localization::shared()` behind
    `gc::tr (key, args…)`, listeners for live relabelling, `substitute` for `{1}`, `{2}`…).
    Placeholders are positional `{n}` in key and value; callers format numbers (`%.1f` →
    `juce::String (x, 1)`, `%+d` → explicit sign). `tr` takes UTF-8 literals (`"Import Audio…"`).
    `scripts/convert-strings.py` ran once (it refuses to overwrite without `--force`); el.txt is
    hand-maintained since, with a "JUCE-only" section at the end (`File`, `Quit`, `Settings…`,
    `Settings`). Plan §0 item 4: the five "Mac" strings became "this computer" /
    "αυτόν τον υπολογιστή" in en and el together (table `NEUTRAL_WORDING` in the converter).
    `scripts/check-localization-juce.py` scans `tr (` / `gc::tr (` / `GC_TR_NOOP (` literals
    (adjacent literals joined, comments ignored) in app/gui and app/core, and placeholder
    mismatches; `--self-test` runs first in test-juce.sh. The translations are embedded with
    `juce_add_binary_data` (`gc_resources`, `<GcBinaryData.h>`, namespace `gc_binary`);
    `gc::gui::loadBundledTranslations`. Components that receive a `Localization&` translate
    with a member `tr (const char*)` so the check still sees their keys.
  * Settings: `persist::SettingsStore` = `<root>/settings.json` (one JSON object, atomic write
    per change; an unparsable file is copied to `settings.invalid.json` and the store starts
    empty). `LanguageSettings (store, localization, systemLanguage)`: automatic = Greek when the
    system's primary language is `el`, else English (the Swift bundle rule); applies to the
    Localization at construction and on change. `AppearanceSettings (store, apply)` is a direct
    port. Swift raw values and keys (`appLanguage`, `appAppearance`).
  * GUI (`gc_ui`): `Theme` (palettes from Theme.swift + macOS system colours, custom colour ids
    `ThemeColourIds`, `Theme::colour (component, id)` falls back to the light palette when no
    themed LookAndFeel is installed, `stemColour`, `guitarGlyph`, button styles via the
    `gcStyle` property: `sidebar`, `prominent`), `ThemeController` (owns `GcLookAndFeel`,
    installs it as default, follows OS dark mode in `system`), `CommandRegistry` (18 commands,
    `CommandHandler` interface + `CommandState` for enablement and state-dependent names,
    File/Playback `MenuBarModel`; shortcuts sit in front of the focused component of attached
    windows via a focus listener; plain keys are not taken while a TextEditor has focus,
    command-key ones are; Space auto-repeat is detected from key state because JUCE has no
    repeat flag), `MainWindow` (in-window menu bar off macOS, macOS main menu with Settings… in
    the app menu), `MainComponent` (sidebar + empty library placeholder for WP14),
    `SettingsWindow`/`SettingsComponent` (language menu + appearance segments + privacy text;
    not in the original WP12 file list, the AI engine/library sections come later),
    `DisplayNames` (StemKind, SeparationMode, QualityTier, PracticePreset; SeparationStage later),
    `ArtworkComponent`, `DebugFlags` (both spellings, `--flag=value` too, `-appLanguage` /
    `--app-language` overrides the language for the run only), `Snapshot` (`renderSnapshot` 2×,
    `writePng`, `writeThemedSnapshots` → `<name>-light.png`/`-dark.png`).
    `GuitarCompanionApplication` moved into gc_ui (Main.cpp is one line). With
    `GC_DEBUG_AUTOMATION`, `--gc-debug-snapshot-dir` writes `0-empty-{light,dark}.png` of the main
    window after 1 s and quits unless an import was requested (WP19 continues there).
  * Deviations: PlaybackShortcutTests are ported headless as `CommandRegistryTests` (key →
    command, enablement, text-editor precedence, focus hook) instead of driving the running
    app; WP19 can still add an end-to-end shortcut walkthrough. The AppLanguageTests chord-name
    cases were already ported by WP1 (MusicTheoryTests). Extra test files: `tests/gui/{Theme,
    AppShell}Tests.cpp`, `tests/persist/SettingsStoreTests.cpp`, `tests/support/LocalizationTests.cpp`
    (each added with its own `target_sources` line at the end of the area CMakeLists.txt).
    `tests/persist/CMakeLists.txt` defines `GC_RESOURCES_DIR` for gc_tests. `MainComponentTests`
    (WP0) now builds MainWindow with a CommandRegistry.
  * For later WPs: implement `gc::gui::CommandHandler` in the AppController glue and call
    `CommandRegistry::stateChanged()` when `CommandState` changes; WP14 replaces MainComponent's
    placeholders (keep `onImportAudio`/`onImportFromWeb` or invoke the commands); use
    `Theme::colour (*this, …)` for app colours and never call `setColour` inside `paint` (relabel
    in `lookAndFeelChanged`); add new UI strings to el.txt (the check fails otherwise).
    `GC_SNAPSHOT_DIR=<dir> gc_tests "[snapshot]"` keeps copies of the main-window snapshots.
  * Goal: a running shell that every UI WP plugs into.
  * Deliverables: `gui/{GuitarCompanionApplication,MainWindow,GcLookAndFeel,Theme,CommandRegistry,DisplayNames,ArtworkComponent}.*`,
    `core/support/Localization.*` (`gc::tr`, placeholder substitution, live language switch
    with a listener so open windows relabel), `core/persist/{SettingsStore,LanguageSettings,AppearanceSettings}.*`,
    `scripts/convert-strings.py` + `app/resources/i18n/el.txt`, `scripts/check-localization-juce.py`
    (wired into test-juce.sh), `gui/DebugFlags.*` (argument parsing for §5 WP19, both
    `--gc-debug-root` and `-GCDebugRoot` spellings), `gui/Snapshot.*` (component → PNG at 2×
    scale, light and dark).
  * Test spec: AppLanguageTests (`selectionChangesStringsImmediatelyAndSurvivesRelaunch`),
    AppearanceSettingsTests, new `CommandRegistryTests` (the PlaybackShortcutTests
    expectations: Space toggles and ignores auto-repeat; Cmd/Ctrl-. stops; arrows seek ±5 s;
    `[ ] \ - = k t b r` work; typing in a TextEditor is not intercepted; commands are
    disabled without a loaded song), `SnapshotTests` (renders a component to PNG
    headless), localisation coverage check.
  * Owns: `app/gui/{GuitarCompanionApplication,MainWindow,GcLookAndFeel,Theme,CommandRegistry,DisplayNames,ArtworkComponent,DebugFlags,Snapshot}.*`, `core/*/support/Localization.*`, `core/*/persist/{SettingsStore,LanguageSettings,AppearanceSettings}.*`, `app/resources/**`, the two scripts, `app/tests/gui/{CommandRegistry,Snapshot}Tests.cpp`, `app/tests/persist/{AppLanguage,AppearanceSettings}Tests.cpp`.
  * Size: ~2.2k lines.

- [x] **WP13 — AppController (non-GUI port of AppModel)**
  * Done (branch `feature/juce-port-wp13`). API: `gc::app::AppController (paths, PlaybackEngine&, Executor&,
    AppControllerOptions)` in `app/AppController.h` (sources `AppController.cpp` library/worker/separation/playback,
    `AppControllerAnalysis.cpp`, `AppControllerMix.cpp` leveling/backing/mixes/export, `AppControllerImport.cpp`
    web import, `AppControllerExecutor.cpp`); seams in `app/AppControllerSupport.h`: `Executor` (`background`,
    `post`, `postAfter`, `waitForBackgroundWork`; the app uses `ThreadPoolExecutor` = `juce::ThreadPool` +
    `MessageManager::callAsync`/`Timer::callAfterDelay`), `StudioHooks` (what AppModel calls on StudioModel:
    stopRecording, finishSession, playbackStarted/Stopped, refreshStats, isRecording, isProcessingTake,
    isRecordingBlocked, toggleRecording; no-op defaults) and `AudioOutput` (`songLoaded(rate)`/`songUnloaded()`
    for the audio host). `gc::worker::SeparationService` + the `WorkerConnection` interface (`ClientConnection`
    owns a `WorkerClient`) in `worker/SeparationService.h`. GUI glue: `gc::gui::AppControllerCommands`
    (`gui/AppControllerCommands.*`) implements `CommandHandler` from the controller's state and calls
    `CommandRegistry::stateChanged()` (via `attach`) only when the `CommandState` changes.
  * Threading: every public method is message-thread only; listeners (`AppController::Listener::appControllerChanged`)
    run there. Blocking work (import, hello/list/separate/transcribe, analysis, click file, waveform, leveling,
    backing, export, yt-dlp, LRCLIB) goes through `Executor::background`; background lambdas never touch the
    controller, results come back through a `MainThread` poster guarded by a weak "alive" token, and stale results
    are dropped by per-flow generation counters (Swift task cancellation). Debounced saves (mixer, practice) are
    `postAfter(400)` with a generation check. The destructor cancels the separation/backing/web-import tokens and
    waits for the background work. Tests drive a `ManualExecutor` (queues + manual clock) and an in-process
    `FakeWorker` that writes real stems.
  * Red/green: SeparationService 6/6 red against a stub (+1 escape test red), AppController 60/60 red against a
    generated no-op stub (4 negative tests passed at first and got positive preconditions), the executor test was
    proven by a mutation (no wait); full suite `test cases: 705 | 704 passed | 1 skipped`
    (`SKIP_PYTHON=1`; the skip is the worker integration test), swift-compat and the localisation check pass.
  * Deviations: `importFiles`, `backupAndDelete`, `exportSong`/`exportAllStems` take the files/folders the GUI
    chose (panels are WP14); the reveal is the `onReveal` callback. `importFromWeb` takes the user's
    `DownloadPermission` and the downloader is injectable (`AppControllerOptions::webDownloader`, default
    `URLDownloader::download`); tools are argv prefixes from `ToolLocator` (yt-dlp only together with FFmpeg).
    Deleting a song (and a take) stops playing its files first because Windows cannot delete mapped files (Swift
    deleted, then unloaded). SeparationService removes previous stems folders only when they resolve inside
    `stems/` (no `..`, `\`, `:`, symlinks). Export folder and file names replace `/ \ :` in the title with `-`.
    `WorkerClientError::transcriptionUnavailable` becomes `TranscriptionError::unavailable`. Worker backend/device
    (`workerBackend`/`workerDevice` in settings.json) are read at start and `setWorkerOptions` saves them and
    restarts the worker (after a running separation). One `LyricsSearch` is shared (`searchLyrics`). Waveform
    cache JSON uses `persist::jsonNumber(float)`.
  * Files outside the "Owns" list, kept minimal: `gui/{include/gc/gui,src}/AppControllerCommands.*` and one line
    in `gui/CMakeLists.txt` (the CommandHandler adapter must live in gc_ui), `core/src/worker/CMakeLists.txt`
    and `tests/worker/CMakeLists.txt` (one line each), new `core/src/app/CMakeLists.txt`,
    `tests/app/{CMakeLists.txt,AppControllerTestSupport.h,AppControllerExecutorTests.cpp}`.
  * For later WPs: WP14/15/16 read state from the controller and listen with `AppController::Listener`; call
    `dispatchNotifications()` from the 30 Hz UI timer (end-of-song). Create `AppControllerCommands`, `attach` it to
    the `CommandRegistry` and set `onImportAudio`/`onImportFromWeb`/`onShowSettings`. WP9: implement
    `AudioOutput` (open the device at `songLoaded`'s rate keeps unity playback bit-exact) and pass it with
    `setAudioOutput`. WP17: implement `StudioHooks` in StudioController and `setStudio` it (StudioModel used
    `app.songs`, `save`, `reloadTakes`, `showError`, `engine()`, all public here). The app wires
    `WorkerFactory` as `WorkerLocator::launch (paths, WorkerLocator::currentContext(), options)` →
    `std::make_shared<worker::ClientConnection>`, or nullptr when not configured.
  * Goal: all app behaviour testable without components.
  * Inputs: `App/AppModel*.swift`, `Library/SeparationService.swift`.
  * Deliverables: `core/app/AppController*.cpp`, `core/worker/SeparationService.*`. Covers
    import, web import, edit info, favourite, delete (stale-confirmation check),
    backup-and-delete, delete stems, worker connect/status, separation job (bookmark restore),
    load/unload player, waveform cache, rate/pitch/loops/saved loops/presets/mixes, debounced
    saves, practice tracking, analysis (prepare/reanalyse/corrections/metronome/count-in/click
    file), vocal leveling and backing, export (single and all stems), transcription call.
    Threading: blocking work on a `ThreadPool`; results posted to the message thread.
  * Test spec: SeparationServiceTests; PracticeExperienceTests
    `interruptedSeparationOnlyRestoresSameSongWithStems`; new `AppControllerTests` for each
    flow listed, using the stub worker and synthetic stems (mirrors DebugAutomation's checks).
  * Owns: `app/core/*/app/AppController*`, `core/*/worker/SeparationService.*`, `app/tests/app/AppController*Tests.cpp`, `app/tests/worker/SeparationServiceTests.cpp`.
  * Size: ~2.8k lines.

- [x] **WP14 — UI: library, sidebar, song detail, separation, export**
  * Done (branch `feature/juce-port-wp14`), together with the app-shell wiring. Views in `gui/library/`
    (`LibraryViews.h`: WorkerStatusBadge, Sidebar, SongList with search/sort/sections/context menu, EmptyLibrary,
    `confirmRemoval`; `RootComponent.h`: RootComponent, SheetOverlay, WebImportDialog; `Dialogs.h`: the `Dialogs`
    seam for file/folder choosers and alerts, `NativeDialogs` in the app, `FakeDialogs` in tests) and
    `gui/detail/` (`DetailViews.h`: EngineChoice, SeparationSetup, SeparationProgress, ExportMenu,
    SongInfoDialog, SongDetail; `ViewSlots.h`). Every view talks to `AppController` only.
  * Mount points for later WPs: `gc::gui::ViewSlots` (`detail/ViewSlots.h`) — `practiceDisplay`, `practice`,
    `mixer`, `takes`, `lyricsEditor` (`SongView`: `(AppController&, const Uuid&) -> unique_ptr<Component>`),
    `transportBar`, `statistics` (`AppView`: `(AppController&)`), `showGuitarWindow`, `showSettings`. An empty
    slot shows a dashed `SlotPlaceholder`. Contract: the mounted component sets its own height (`setSize` or
    `setBounds` height), the host sets the width and relayouts when the child is resized. SongDetail stacks the
    practice body as setup (when separating again) → practiceDisplay → practice → mixer → takes; the transport bar
    sits under the detail column while a song is loaded; statistics replaces the detail. The app fills the slots
    in `makeViewSlots()` (`GuitarCompanionApplication.cpp`).
  * App shell: `GuitarCompanionApplication` owns paths/settings/theme, `ThreadPoolExecutor`, `PlaybackEngine`,
    WP9 `AudioHost` (created after the engine, destroyed first; opened from settings `audioDevice`, its
    `stateXml()` saved back), `AudioHostOutput` (`AppWiring.h`: sets the host's sample rate at `songLoaded`),
    `AppController` with `makeWorkerFactory(paths)` (`WorkerLocator::launch` → `ClientConnection`),
    `AppControllerCommands` attached to the registry, `NativeDialogs`, `RootComponent` in `MainWindow` (which now
    takes its content), and one 30 Hz UI timer (`dispatchNotifications()`, `AudioHost::pollTuner()` → a tuner
    sink for WP17). Plug-in scan child mode runs before any window; `moreThanOneInstanceAllowed()` is true with
    `--gc-scan-plugin` or debug flags (`allowsAnotherInstance`). `DebugWalkthrough` (debug builds) runs the WP12
    flags: empty → import → edit info → rename → setup → separating → loaded → statistics, writing
    `0-empty`, `1-imported`, `1b-edit-info`, `1c-renamed`, `1d-setup`, `2-separating`, `3-loaded`, `6-statistics`.
  * Red/green: 37/37 new cases red against stubs (one crashed), then green; the later visual fixes each started
    red (theme-switched text colour, progress Cancel size, label line count). Full suite
    `test cases: 779 | 778 passed | 1 skipped` (`SKIP_PYTHON=1`), swift-compat and the localisation check pass.
    The real app ran the walkthrough on an 8 s fixture with the torch backend on the CPU (exit 0, stems
    vocals/instrumental). A hidden `[snapshot-tour]` test renders every view state in light/dark, en/el
    (`GC_SNAPSHOT_DIR=<dir> gc_tests "[snapshot-tour]"`).
  * Deviations: `MainComponent` (WP12 placeholder) is replaced by `RootComponent`; `MainWindow` takes its content
    component. Sheets (song info, web import, lyrics editor slot) are in-window overlays, alerts go through
    `Dialogs::ask`. The separation setup also shows the AI engine choice (backend: Automatic/PyTorch, MLX on macOS
    only, device: Automatic/CPU, CUDA off macOS) so the CPU can be chosen where separation starts, and the stage
    text says "Separating stems on the CPU…" when the worker runs on the CPU (new strings in `el.txt`). The focus
    button tooltip shows the per-OS shortcut (⇧⌘F on macOS, Ctrl+Shift+F elsewhere).
  * Files outside the "Owns" list: the shell files (`GuitarCompanionApplication.*`, `MainWindow.*`, deleted
    `MainComponent.*`, new `AppWiring.*`, `DebugWalkthrough.*`), `DisplayNames.*` (stage with device),
    `gui/CMakeLists.txt`, `resources/i18n/el.txt`, and the WP12 shell tests (`MainComponentTests`,
    `AppShellTests`, `SnapshotTests`, new `AppWiringTests`) that used `MainComponent`.
  * For later WPs: WP15/WP16/WP17 fill `makeViewSlots()` in `GuitarCompanionApplication.cpp` (comments mark each
    slot); WP16's PracticeDisplay goes into `practiceDisplay`, StatisticsView into `statistics`, and the focus
    button/`detailMaxWidth` live in SongDetail's header (930 px, 1250 in focus mode). WP17 sets
    `showGuitarWindow`/`showSettings` and replaces the tuner sink. WP19 extends `DebugWalkthrough` from
    `3-loaded` (mixer, lyrics, songbook, focus).
  * Deliverables: `gui/library/*`, `gui/detail/*` (RootComponent, Sidebar with sections/artists/
    statistics, WorkerStatusBadge, SongList/SongRow with artwork and stem count, EmptyLibrary,
    drag & drop, SongInfoDialog, SeparationSetup (goals, quality, unavailable reasons,
    download estimate), SeparationProgress (stage, fraction, cancel), ExportMenu,
    WebImportDialog with permission confirmation).
  * Test spec: component tests with a fake AppController (selection survives clicking blank
    list area, delete clears selection, sort control stays within the list column: the
    `checkSongList` assertions); snapshot `1-imported`, `1b-edit-info`, `1c-renamed`, `1d-setup`,
    `2-separating` produced by WP19.
  * Owns: `app/gui/{library,detail}/**`, `app/tests/gui/{library,detail}/**`.
  * Size: ~2.5k lines.

- [x] **WP15 — UI: practice view, mixer, transport**
  * Done (branch `feature/juce-port-wp15`). Mount API (all `gc::gui`, message thread, each takes the
    `app::AppController&` and listens to it and to the language itself):
    `PracticeView (app)` (30 Hz timer: playhead, tempo at the playhead, metronome lights;
    `preferredHeight (width)` + `onPreferredHeightChanged`; `setDisplayComponent (component*, heightForWidth)`
    is WP16's mount point for the practice display between the quick mixes and the waveform),
    `Mixer (app)` (`preferredHeight (width)` + `onPreferredHeightChanged`; 20 Hz meters; collapsed when created
    in focus mode), `TransportBar (app, CommandRegistry* = nullptr)` (`preferredHeight` 52; with the registry the
    buttons go through `invokeDirectly` and tooltips name the keys; its 20 Hz timer calls
    `AppController::dispatchNotifications()`). Sub-components (`WaveformView`, `ChordLane`, `TempoKeyBar`,
    `MetronomeLights`, `LoopControls`, `SavedLoops`, `SpeedControl`, `PitchControl`, `QuickMixBar`,
    `ChannelStrip`, `ChannelButton`) take the controller too and can be used alone. View logic without
    components: `practice/PracticeFormat.h` (texts, `dragRegion` = Swift `region(for:)` with
    `LoopRegion::moving`); glyphs and `IconButton` in `practice/PracticeWidgets.h`.
  * Red/green per component (stubs first; e.g. format 41/42 failing, waveform 5 failing, tempo bar 23/51,
    controls 13/20, view 16/25, transport 8/13 against a stub); full suite
    `test cases: 787 | 786 passed | 1 skipped` (`SKIP_PYTHON=1`), localisation check and swift-compat pass.
    Component tests drive a real `AppController` (`AppFixture` from tests/app) with a loaded synthetic song
    (`tests/gui/practice/PracticeTestSupport.h`: synthetic mouse events, `press`, menu item lookup).
    `PracticeSnapshotTests` writes `wp15-practice-{en,el}[-narrow]-{light,dark}`, `wp15-focus-*` and
    `wp15-saved-loops-*` (to `GC_SNAPSHOT_DIR` when set); `3-mixer-dark`/`4-mixer-light` stay with WP19.
  * Deviations: CMake wiring is one `add_subdirectory` pair appended to `gui/CMakeLists.txt` and
    `tests/gui/CMakeLists.txt` (sources listed in `gui/src/{practice,mixer}/CMakeLists.txt`). Take lanes are
    not in the mixer: the Swift mixer has none, takes are WP17's `TakesView`. The transport has no
    "Input on" button and no recording-block banner: `StudioHooks` exposes neither the input state nor the
    block reason (WP17 can add `isInputOn()`/`recordingBlockReason()` and the transport shows them); the
    record button only follows `isRecordingBlocked()`/`isRecording()`. SwiftUI switches are JUCE toggle
    buttons; menus are `PopupMenu`s built by public functions (`tempoMenu`, `meterMenu`, `keyMenu`,
    `mixMenu`) so tests can run their items; the saved loops popover is a `CallOutBox`; "Rename Mix" is an
    async `AlertWindow`. Key names stay "A minor" in Greek, as in Swift. Slider thumbs are white on white in
    light mode (GcLookAndFeel, WP12).
  * Deliverables: `gui/practice/{PracticeView,QuickMixBar,WaveformView,ChordLane,TempoKeyBar,MetronomeLights,LoopControls,SpeedControl,PitchControl,SavedLoops}.*`, `gui/mixer/*` (Mixer, ChannelStrip with meter, ChannelButton, TransportBar).
  * Test spec: WaveformView drag creates/moves loop edges (uses `LoopRegion.moving`); mixer
    strip order = `practiceOrder`; snapshots `3-mixer-dark`, `4-mixer-light`.
  * Owns: `app/gui/{practice,mixer}/**` except ChordGuide/FretDiagram, `app/tests/gui/{practice,mixer}/**`.
  * Size: ~2.5k lines.

- [x] **WP16 — UI: chord guide, lyrics, focus mode, statistics**
  * Done (branch `feature/juce-port-wp16`). Self-contained components in `gc_ui`, each taking
    `gc::app::AppController&` and listening with `AppController::Listener` + `Localization::Listener`:
    `ChordGuideView` (`gui/practice/ChordGuide.*`: `ChordGuideViewModel` cue → panels, Greek solfège reading via
    `Chord::secondaryName (app language)`, ≈ uncertain, slash bass, change target with the four-beat dot; layouts
    large/regular/stacked = ViewThatFits; 60 Hz timer while playing, 10 Hz paused), `FretDiagram`
    (`gui/practice/FretDiagram.*`, `FretDiagramGeometry` = the Swift canvas maths), `PracticeDisplay`
    (`gui/lyrics/PracticeDisplay.*`: the Chord diagrams / Lyrics / Lyrics + Chords segments, edit button, "Add Lyrics…"
    prompt, owns the ChordGuideView or LyricsReader, opens `LyricsEditorWindow` while `editingLyrics()`),
    `LyricsReader` (highlight, click-to-seek clearing a loop that does not contain the line, Auto-scroll centring,
    songbook rows via `WordFlowLayout`), `LyricsEditor` + `LyricsEditorWindow` (LRCLIB search through
    `searchLyrics`, transcription through `transcribeVocals` with Stop = cancel token, LRC/TXT import via
    `Lyrics::read`, Save / Remove Lyrics), `FocusMetrics` + `showsFocusToggle` + `FocusModeButton`
    (`gui/focus/FocusMode.*`), `StatisticsView` + `formatPracticeDuration`/`formatStreak`/`weekdayAbbreviation`/
    `PracticeChartScale` (`gui/library/Statistics.*`), `localizedDecimal` (`gui/lyrics/LocalizedNumber.*`).
    Sources live in `gui/src/<area>/`, headers in `gui/include/gc/gui/<area>/`; one `target_sources` block appended
    to `gui/CMakeLists.txt` and three `add_subdirectory` lines in `tests/gui/CMakeLists.txt`.
  * Red/green: tests written first against compiling stubs (62 cases; 1 passed on the stub and was given a positive
    precondition), then green; full suite `test cases: 789 | 788 passed | 1 skipped` (`SKIP_PYTHON=1`),
    swift-compat and the localisation check pass. Tests: `tests/gui/chordguide/{FretDiagram,ChordGuide,FocusMode}Tests`,
    `tests/gui/lyrics/{WordFlowLayout,LyricsReader,LyricsEditor,PracticeDisplay,PracticeSnapshot}Tests`,
    `tests/gui/statistics/StatisticsTests`; shared fixture `tests/gui/lyrics/PracticeFixture.h` (loaded song with
    stems, stored analysis with C F G7 Am C/E G, LRC lyrics, practice sessions; `LanguageScope`).
    `GC_SNAPSHOT_DIR=<dir> gc_tests "WP16 snapshots*"` writes chord-guide(-narrow/-focus), lyrics, lyrics-empty,
    songbook(-focus), lyrics-editor(-draft), 6-statistics(-empty) in en/el × light/dark and fret-diagrams.
  * Deviations: Transcribe Vocals is offered only when the worker is ready and reports `supportsTranscription`
    (plan §0.2; Swift showed it whenever the song had vocals). The transcription language menu shows endonyms
    ("Deutsch", "Ελληνικά"; JUCE has no locale display names). Weekday abbreviations are new el.txt keys
    (`Sun`…`Sat`). Decimals ("In 1,3 s", axis ticks) follow the app language, not the OS locale. No
    reduce-motion handling (JUCE exposes no such setting). The chart's y-axis ticks are computed (1/2/2.5/5 × 10ⁿ)
    rather than Swift Charts' automatic axis. LRCLIB's 300 ms request spacing is shared by every editor.
  * For later WPs (mount API): WP15's PracticeView mounts `PracticeDisplay (controller)` at the top of the practice
    panel, sizes it with `preferredHeight (width)` and re-lays out on `onPreferredHeightChanged`; it uses
    `FocusMetrics::of (controller)` for the waveform/chord-lane/quick-mix heights. WP14 mounts
    `StatisticsView (controller)` as the detail when `showStatistics()` (it refreshes itself on show), puts
    `FocusModeButton (controller, song.id)` in the song detail header (it hides itself; width `preferredWidth()`),
    caps the detail width at `FocusMetrics::of (controller).detailMaxWidth` and hides the sidebar/list while
    `focusMode()`. WP17's StudioController may pass a `StatisticsView::Source` (default: the library's
    `practice_sessions` via `manager().store().sessions()`). WP19 can drive `PracticeDisplay::editorWindow()` and
    the components' accessors for the `lyrics`, `lyrics-editor`, `songbook`, `songbook-focus`, `6-statistics` shots.
  * Deliverables: `gui/practice/{ChordGuide,FretDiagram}.*`, `gui/lyrics/*` (PracticeDisplay,
    LyricsReader with click-to-seek, WordFlowLayout songbook, LyricsEditor with LRC/TXT import,
    LRCLIB search, Transcribe Vocals when the worker reports the capability), Focus Mode
    layout, `gui/library/Statistics.*`.
  * Test spec: FretDiagram renders barre/muted/open strings from `GuitarShape` (snapshot
    compare); snapshots `lyrics`, `lyrics-editor`, `songbook`, `songbook-focus`, `6-statistics`.
  * Owns: those files, `app/tests/gui/{lyrics,chordguide,statistics}/**`.
  * Size: ~2k lines.

- [x] **WP17 — StudioController + UI: guitar window, settings window**
  * Done (branch `feature/juce-port-wp17`). `gc::app::StudioController (AppController&, StudioAudio&,
    SettingsStore*, Executor&, Options{requestMicrophone, now, temporaryDirectory})` in `app/StudioController.h`
    ports StudioModel and implements `StudioHooks` (it calls `app.setStudio(this)` itself and listens to the
    app). Hosting stays out of gc_core through the abstract `StudioAudio` seam (devices, `apply(RigSettings)`,
    `makeInput`, tuner, `takeAlignment(userCorrection)`, recorder attach/detach, plug-in list/scan/load);
    `gui/studio/HostStudioAudio` implements it (and `AudioOutput`) on `AudioHost` + `PluginCatalog`. Rig settings
    persist under `rigSettings`, the tuner reference under `tunerReference`, the device under `audioDevice`.
    Plug-in scans run on `Executor::background`; instances are created on the message thread when the input
    opens. UI: `GuitarPanel` (input switch, latency, meter with clip, `TunerView`/`CentsGauge`, device/channel/
    buffer/monitor, Clean/Crunch/Lead, amp/effect knobs, plug-in picker + scan, latency correction), `GuitarWindow`,
    `PluginEditorWindow`, `TakesView` (mute, volume, rename, delete) and `RecordButton`, and
    `gui/settings/SettingsComponent` (general, audio output device, AI engine status/backend/processor incl.
    CPU/models, library folder + worker log, privacy). Tests: `tests/app/StudioControllerTests.cpp` (fake
    `StudioAudio`), `tests/gui/studio/*` (HostStudioAudio on the manual test device and `gc_test_plugin`,
    panel/takes/runtime component tests, snapshots `5-studio-*`, `takes-*`, `settings-*`),
    `tests/gui/settings/*`.
  * App wiring (for WP14): create `gui::StudioRuntime (app, settings, executor, &commandRegistry)` after the
    AppController and destroy it before the AppController and the engine. It owns the AudioHost (opened from
    the saved `audioDevice`, saved on change), the PluginCatalog (`<root>/plugins.xml`), HostStudioAudio, the
    StudioController and the windows; it calls `app.setAudioOutput`, follows `app.showGuitarPanel()` with the
    guitar window (closing it calls `setShowGuitarPanel(false)`) and polls the tuner at 30 Hz. Accessors:
    `studio()`, `audioHost()`, `pluginCatalog()`, `showPluginEditor()`, `deviceError()`. Settings window:
    `SettingsWindow (SettingsContext{language, appearance, &app, &runtime->audioHost(), reveal}, onClose)`.
    Song detail: embed `TakesView (app, runtime->studio(), songID)` and `RecordButton (runtime->studio())`. The
    default plug-in scanner runs this executable with `--gc-scan-plugin`, so `initialise` must call
    `PluginScanProcess::runChild` first (WP9 note) and allow more than one instance.
  * Deviations: no "Install GPU support" entry (not in this WP's deliverables). The takes "backup" is the song
    level "Save Takes and Remove…" (Swift RootView, WP14 via `AppController`), not a TakesView action. Take dates
    show as `YYYY-MM-DD HH:MM` (Swift used a localized date style). The "Audio Unit" section is "Effect Plug-in";
    tone preset names are translated. Settings texts wrap to their measured height.
  * Files outside the "Owns" list, kept minimal: `gui/CMakeLists.txt` and `tests/gui/CMakeLists.txt` (two
    `add_subdirectory` lines each), `gui/{include/gc/gui,src}/SettingsWindow.*` (SettingsComponent moved to
    `gui/settings`, a `SettingsContext` constructor added, content in a scrolling viewport), `core/src/app/
    CMakeLists.txt` and `tests/app/CMakeLists.txt` (one source each), `tests/app/StudioTestSupport.h`,
    `resources/i18n/el.txt` (new strings).
  * For WP18: `StudioController::Options::requestMicrophone` is the hook for the macOS permission request
    (default grants); migrating the Swift `plugin` setting (AU component triple) to a `PluginReference` is left to
    the settings migration.
  * Deliverables: `core/app/StudioController.*` (port of StudioModel: input session, tuner
    feed, recording toggle with alignment, plug-in load/editor, stats refresh, device list),
    `gui/studio/*` (GuitarPanel, LevelMeter with clip, TunerView, CentsGauge, effects
    controls with Clean/Crunch/Lead, plug-in picker + editor window, TakesView with
    mute/volume/rename/delete/backup, RecordButton), `gui/settings/SettingsComponent.*`
    (language, appearance, AI engine: backend + device choice, CPU option, models
    folder/installed list, library folder, privacy text).
  * Test spec: `StudioControllerTests` (record → stop produces an aligned take using the
    offline host; recording blocked while looping; transport change ends the take);
    snapshot `5-studio`.
  * Owns: `app/core/*/app/StudioController*`, `app/gui/{studio,settings}/**`, matching tests.
  * Size: ~2.5k lines.

- [x] **WP18 — Settings migration and polish (macOS)**
  * Done (branch `feature/juce-port-wp18`). `gui/platform/SwiftPreferences`: `readSwiftPreferences (plist)`
    (CoreFoundation, XML or binary, read only) and `readSwiftPreferencesDomain()` (CFPreferences on the Swift
    domain, read only; nothing on Windows/Linux); `importSwiftPreferences (settings, prefs)` runs while
    `importedSwiftPreferences` is absent and then sets it (also when there was nothing to import), keeps values
    settings.json already holds, skips invalid values (`appLanguage` el|en, `appAppearance` light|dark, finite
    `tunerReference` clamped to 430…450, `rigSettings` JSON `Data` that decodes as RigSettings, stored as the JSON
    object, `plugin` triple kept). `gui/platform/LegacyPlugin::adoptLegacyPlugin` turns the Swift AU triple into a
    `pluginID`: catalog cache first, otherwise a one-off out-of-process `scanFile ("AudioUnit",
    "AudioUnit:Effects/<type>,<subtype>,<manufacturer>")` (blocking, first launch only), then
    `StudioController::loadPlugin`. `gui/platform/MicrophonePermission`: `requestMicrophoneAccess` is the
    app's `StudioController::Options::requestMicrophone` (AVCaptureDevice in `MicrophonePermission_mac.mm`,
    AVFoundation linked into gc_ui on Apple; authorized elsewhere); the answer arrives on the message thread.
    `gui/platform/WindowStateKeeper` restores/saves the main window under `mainWindow` (debounced 500 ms and on
    shutdown; JUCE moves an off-screen state back onto a display). `packaging/macos/Info.plist.in` is merged with
    `PLIST_TO_MERGE` (CFBundleDevelopmentRegion, CFBundleLocalizations en/el, LSApplicationCategoryType,
    NSSupportsAutomaticTermination, NSMicrophoneUsageDescription with the Swift text "…on this Mac.") and
    `packaging/macos/{en,el}.lproj/InfoPlist.strings` go into the bundle's Resources.
    Tests: `tests/gui/platform/*` (fixture plists in `tests/fixtures/swift-preferences/`, a throwaway CFPreferences
    domain, Apple's AULowpass for the legacy plug-in, the built bundle's Info.plist and strings).
  * Deviations: sources live in `gui/{include/gc/gui,src}/platform` (the gui layout), the strings files in
    `packaging/macos/<lang>.lproj/` (new files in WP20's folder). The import is skipped when a debug root is given
    (walkthroughs start clean). Only the main window's place persists. The Windows/Linux menu bar already existed
    (MainWindow + CommandRegistry File menu with Settings… and Quit); unchanged. Info.plist.in must not contain
    `;` (CMake list separator; configure fails with a message). On macOS gc_tests depends on the app bundle.
  * Files outside the "Owns" list, kept minimal: `gui/CMakeLists.txt` (PLIST_TO_MERGE, mic text "this Mac",
    `add_subdirectory(src/platform)`), `tests/gui/CMakeLists.txt` (one `add_subdirectory`),
    `gui/src/GuitarCompanionApplication.cpp` (import before the language settings, microphone hook and legacy
    plug-in around the StudioRuntime, window state keeper).
  * Deliverables: optional import of Swift UserDefaults (CFPreferences) into `settings.json` on
    first launch; microphone permission request on macOS (`RuntimePermissions` / AVCaptureDevice
    authorization; `NSMicrophoneUsageDescription` in en + el `InfoPlist.strings`); Windows/Linux
    menu bar; window size/position persistence.
  * Test spec: migration unit test with a fixture plist; Info.plist contains the usage strings.
  * Owns: `app/gui/platform/**`, `app/packaging/macos/Info.plist.in`, tests.
  * Size: ~800 lines.

- [x] **UI integration (after WP14–WP17)** (branch `feature/juce-port-uiint`)
  * `makeAppViewSlots (commands, studioRuntime, showSettings)` (`gui/AppWiring.h`) fills WP14's `ViewSlots`:
    practice = WP15 `PracticeView` with WP16 `PracticeDisplay` mounted through `setDisplayComponent` (the separate
    `practiceDisplay` slot is gone), `Mixer`, `TransportBar` with the `CommandRegistry`, `StatisticsView`, the
    lyrics editor as the shell's sheet (`LyricsEditor`; `PracticeDisplay::presentEditor` is a no-op so there is
    one editor), `TakesView` (with its `RecordButton`) and `showGuitarWindow` when a `StudioRuntime` exists.
    Practice and mixer sit in a small host that follows `preferredHeight (width)`.
  * One AudioHost/AudioDeviceManager (decision 21): the shell's own `AudioHost` and the `AudioHostOutput` adapter
    are removed; `StudioRuntime` (created after the controller and the command registry, destroyed before them)
    owns the host and sets `HostStudioAudio` as the app's audio output and the tuner poll. Settings open with the
    full `SettingsContext` (app, audio host, reveal, GPU support).
  * The song header uses WP16's `FocusModeButton` (one toggle, per-OS shortcut in its tooltip) and
    `FocusMetrics::detailMaxWidth`. `showGuitarPanel()` is a persistent flag (WP17): RootComponent no longer
    resets it, it only brings the window forward when the flag turns on.
  * `StudioHooks` gained `isInputOn()`, `setInput()` and `recordingBlockReason()` (StudioController overrides
    them); the transport shows "Input on" (turns the input off) and the block reason in a strip above the bar with
    Clear Loop for a loop, polled from its timer. `GcLookAndFeel::drawLinearSlider` draws knobs with a rim and
    shadow (light-theme thumbs were invisible). The settings' CUDA choice now matches `cuda:0`.
  * Install GPU support: `gc::app::GpuSupport` (`installCommand` argv per docs/WORKER_PROTOCOL.md, NVIDIA driver
    check, background install with cancel and worker restart) and a "GPU support" row in Settings → AI Engine.
    WP20 must ship `worker/uv[.exe]`, `worker/torch-cuda.txt` and `worker/torch-cpu.txt` in the runtime.
  * The debug walkthrough adds `3b-mixer`, `3c-focus`, `3d-loop`, `5-guitar`, `7-settings`.

- [x] **WP19 — Debug automation walkthrough and shortcut self-test**
  * Done (branch `feature/juce-port-wp19`). `DebugWalkthrough` (`gui/DebugWalkthrough.*`, kept from WP14 instead of a
    new `DebugAutomation.*`) now runs the whole Swift sequence after `3-loaded`: play; with a guitar stem the Guitar
    Practice preset, 75 %, −2, loop 8–16 saved, seek 9; otherwise instrumental muted, vocals 0.7, steady backing and
    vocal leveling (`steady backing …`, `vocal leveling …` lines, `3b-vocal-leveling`); `playing=…`; analysis line,
    metronome + one-bar count-in; with `--gc-debug-lyrics` the lyrics, `lyrics-editor` (the shell's sheet),
    `songbook` (+2) and `songbook-focus` (seek 15) shots; then `3b-mixer`, `3c-focus`, `3d-loop`, `5-studio`
    (renamed from the integration's `5-guitar` to the Swift name), `3-mixer-dark.png`/`4-mixer-light.png` (one
    theme each, Swift names), the `rate=… preset=… waveform=…` line, finish session, `6-statistics` with the
    `stats …` line, `7-settings`, `done`. Steps may carry a timeout (backing/leveling 10 s, analysis 30 s).
  * `ShortcutSelfTest` + `ShortcutSelfTestRunner` (`gui/ShortcutSelfTest.*`; `--gc-debug-root` +
    `--gc-debug-shortcut-test <audio>` → `<root>/shortcuts.txt`, `[shortcuts]` lines, quit): the Swift
    `checkShortcuts`/`checkSongList` through the window's native peer (`ComponentPeer::handleKeyPress` /
    `handleKeyUpOrDown`) against the live app, extended to every CommandRegistry shortcut: Space start / held
    (auto-repeat) / pause / resume, ⌘. stop, ←/→, − and =, [ ] \, K, T (×4), B (a beat at the playhead), R (acts
    only when a take may start; stops the take and playback), ⇧⌘F twice, ⇧⌘G, ⌘, (settings window), ⌘O (the shell
    counts requests instead of opening the native chooser), ⇧⌘O (web sheet), typing " k" in a TextEditor,
    blank-area/other-row clicks and delete in the song list, − after unload. Failure texts are the Swift ones.
  * `app/tools/walkthrough/`: `run.sh <out> [app] [-- app args]` (shortcut test + walkthrough with lyrics; exits
    non-zero on a `FAIL` line, a failed shortcut, no `done` or a missing PNG; Linux under xvfb + openbox),
    `stub_worker.py` (protocol v1 stand-in via `GC_WORKER_PYTHON`, vocals/band4/band6 catalog, "separates" by
    rendering the parts), `fixture.py` (20 s synthetic song, 120 BPM, C G Am F, standard library only), `song.lrc`.
    CI: new `walkthrough` job in `juce.yml` (macOS arm64 + Linux x64; builds only the debug app; uploads
    snapshots, logs and shortcuts.txt as `walkthrough-<os>` artifacts). AGENTS.md describes both apps' walkthroughs.
  * Red/green: `tests/gui/DebugAutomationTests.cpp` (4 cases: passes against the real controller, registry, main
    window and song list; names broken shortcuts; import failure; report format) red on a stub (12 assertions, 6
    failed), then green. Full suite `test cases: 945 | 943 passed | 1 failed | 1 skipped` on one random order — the
    known order-dependent Greek-language flake in `StatisticsTests` (passes alone and on 3 further random orders);
    then green. Ran locally on macOS (vocals/el, vocals/en, band6/en): `all shortcuts passed`, walkthrough `done`,
    38 PNGs each, inspected.
  * Deviations: clicks in the self-test go to the component under the point (`mouseDown`/`mouseUp`), not through
    `ComponentPeer::handleMouseEvent`, because the OS hit-tests that against the real screen (a covered window gets
    nothing). Position checks (time advanced after Space) run only when an audio device is open (headless CI has
    none). The lyrics shots do not end the run (Swift quits there); the walkthrough restores the loop and display
    and goes on. The Swift synthetic take (`debugRecordSynthetic`, `take …` line) is not ported: it needs a debug
    recorder hook in `StudioController` (WP17); takes are covered by the studio tests. No Windows walkthrough job
    (the stub needs a shebang; `GC_WORKER_PYTHON` must be an executable there) — the shortcut self-test still runs
    on Windows inside `gc_tests`. The Linux job is unverified until CI runs it.
  * Goal: the `-GCDebugRoot/-GCDebugImport/-GCDebugSnapshotDir` workflow on all OSes.
  * Deliverables: `gui/DebugAutomation.cpp`. Flags: `--gc-debug-root <dir>`,
    `--gc-debug-import <audio>`, `--gc-debug-snapshot-dir <dir>`, `--gc-debug-mode
    <vocals|band4|band6>`, `--gc-debug-quality <tier>`, `--gc-debug-lyrics <file>`,
    `--gc-debug-shortcut-test <fixture>`, `--gc-debug-language <el|en>`; the Apple-style
    spellings are accepted too. The walkthrough is the same sequence and the same `[automation]`
    report lines as the Swift file, with the same PNG names (`0-empty` … `6-statistics`,
    `lyrics*`, `songbook*`, `FAIL`). Every window and dialog component is rendered with
    `createComponentSnapshot`. Native file choosers and third-party plug-in editors cannot
    be captured (§6). The shortcut test writes `shortcuts.txt` like the Swift version.
  * Test spec: CI job (macOS + Linux under xvfb + Windows) runs the shortcut self-test with the
    silent fixture and the walkthrough with the stub worker (no GPU), uploads PNGs as
    artifacts, and fails on any `FAIL` line.
  * Owns: `app/gui/DebugAutomation.*`, CI job additions (append-only section of `juce.yml`).
  * Size: ~900 lines.

- [x] **WP20 — Packaging with embedded worker** (branch `feature/juce-port-wp20`)
  * Done. `scripts/build-juce-app.sh` (bash on all three OSes; Git Bash + MSVC on Windows) builds a
    fresh Release configuration in `build/juce/package-build` (`GC_BUILD_TESTS=OFF`,
    `-ffile-prefix-map`/`/d1trimfile` so `__FILE__` holds no checkout path, static MSVC runtime) and
    writes packages to `build/juce/package/`: macOS `Guitar Companion.app` (icon + LICENSE added,
    ad-hoc signed, `codesign --verify --deep --strict`) + ULMO `.dmg`; Windows Inno Setup 6 installer
    (`app/packaging/windows/GuitarCompanion.iss`, per-user install into
    `%LOCALAPPDATA%\Programs\Guitar Companion` by default so GPU support can update the runtime in
    place; Inno Setup is preinstalled on windows-latest, choco fallback in the workflow); Linux AppImage
    (pinned linuxdeploy 1-alpha-20251107-1 + appimagetool 1.9.1, SHA-256 checked, run with
    `APPIMAGE_EXTRACT_AND_RUN=1`; executable `usr/bin/guitar-companion`). `DEBUG_AUTOMATION=1` builds
    the same package with the `-GCDebug*` walkthrough (separate build dir); `GC_PACKAGE_DIR` overrides
    the output folder. No `Packaging.cmake`; `app/packaging/macos/Info.plist.in` is untouched (WP18) —
    the icon key is set with `plutil` on the built bundle.
  * `scripts/bundle-worker.py <worker-dir>`: uv's python-build-standalone 3.12 copied without tests,
    tkinter/Tcl, headers, pkgconfig, `EXTERNALLY-MANAGED` (so the in-app `uv pip install` needs no
    override); `uv export --locked --no-dev --no-header --no-emit-project` + `uv pip install
    --require-hashes --link-mode copy` (Windows/Linux add the PyTorch CPU index, unsafe-best-match).
    Extras: macOS `convert` + `torch-cpu` (MLX default + torch backend), Windows/Linux `torch-cpu`.
    Relocation: macOS libpython id `@rpath` + re-sign, sysconfigdata prefix → `sys.base_prefix`,
    console scripts/`Scripts\` removed, gc_worker `direct_url.json` dropped, bytecode removed.
    Extensions uv built from sdists (diffq on macOS/Linux) keep the uv cache path in their debug info:
    they are stripped (`strip -S` + ad-hoc re-sign on macOS, `strip --strip-debug` on Linux) and only
    their RECORD rows are refreshed (decision 26). Windows/Linux also get `uv[.exe]`,
    `torch-cuda.txt`, `torch-cpu.txt`; every runtime gets `runtime-id.txt` (sha256 of the requirements
    and the gc_worker sources).
  * Read-only packages (AppImage): `GpuSupport::install` copies `<runtime>/worker` to
    `<root>/WorkerRuntime/worker` (staging folder + rename; reused while the runtime id matches,
    replaced otherwise) when the packaged folder is not writable (`Options::isWritable`), then runs uv
    on the copy. `WorkerLocator` prefers `WorkerLocator::userRuntimeBase(paths)` when both
    `runtime-id.txt` match (and only when a packaged runtime exists), with `-B`. Tests: locator +
    GPU support (copy, reuse, replace, copy failure).
  * `--gc-worker-check [<report>]` (`gc::app::WorkerCheck`, compiled into release builds): the app
    starts without windows, waits for the worker (300 s), prints/writes `ready protocol=1 backend=…
    device=… devices=…` and exits 0, or `FAIL …` and exits 1. Use with `--gc-debug-root <tmp>`.
  * `scripts/test-release-juce.py <app|install dir|AppDir>`: build paths (checkout, uv python and cache
    dirs, home off CI) in every file, symlinks, bytecode, `otool -L` of the main binary, GPU install
    files, worker `hello` + `list_models` from a relocated copy with an empty environment (macOS: MLX
    default and `--backend torch`), codesign. Pure helpers of both scripts have pytest tests in
    `app/packaging/tests` (run by the release workflow).
  * `.github/workflows/juce-release.yml` (push to `feature/juce-*`, workflow_dispatch): packaging
    tests → build → checks (macOS: the app copied out of the dmg; Windows: silent `/CURRENTUSER`
    install; Linux: extracted AppImage + the AppImage itself under xvfb) → `--gc-worker-check` →
    size summary (warning above 2 GiB) → workflow artifacts (no releases).
  * Sizes (first green run): dmg 242 MiB (app 1.3 GiB unpacked), Windows installer 204 MiB (runtime
    1.1 GiB installed), AppImage 416 MiB (runtime 1.5 GiB). All far below the 2 GiB asset limit.
  * Local smoke test: the `DEBUG_AUTOMATION=1` package copied out of its dmg, run with an empty
    environment and `workerBackend=torch`, imported a 2 s fixture and separated it with the embedded
    torch-cpu runtime (`band4`, HT-Demucs FT; 4 stems), walkthrough without `FAIL`.
  * Linux packages build on ubuntu-24.04 (glibc 2.39 minimum). CUDA install itself still untested.
  * Deliverables: `scripts/build-juce-app.sh`, `scripts/bundle-worker.py` (macOS arm64 MLX +
    optional torch-cpu; Windows/Linux torch-cpu by default, see §6 CUDA decision), macOS `.app`
    (ad-hoc signed; decision 26 RECORD refresh reused) + `.dmg` via `hdiutil`, Windows
    installer (Inno Setup 6 `iscc` **(unverified on the runner image; fallback CPack NSIS)**),
    Linux AppImage (linuxdeploy + appimagetool), `scripts/test-release-juce.py` (port of
    test-release.py: no build paths, no external symlinks, no `.pyc`, worker answers `hello`
    from a relocated copy with an empty environment), release workflow uploading artifacts.
  * Test spec: test-release-juce on each OS's artifact in CI.
  * Owns: `app/packaging/**`, the scripts above, `.github/workflows/juce-release.yml`.
  * Size: ~1.5k lines.

- [x] **WP21 — Parity audit and documentation** (branch `feature/juce-port-wp21`)
  * Done. The parity audit is §7 below (every ROADMAP Phase 1–5 item, the optional web import,
    lyrics and transcription, and every Swift view, menu and shortcut, each with its JUCE location,
    test or snapshot, and status). Gaps closed here, each red first then green:
    `StudioController::recordSyntheticTake` (the Swift `debugRecordSynthetic`; the walkthrough now
    reports `take … burst at 3.009 s (expected 3.009 s)`), practice time verified through the app
    transport without a device and with WP9's manual test device (the walkthrough's `week=0s` came from
    the lyrics step stopping playback after ~5 s, under the 10 s session minimum; it now resumes, `week=17s`;
    a mutation without `playbackStarted` fails both tests), the transport's "Input on" with the microphone
    glyph, the "Guitar" button of the Swift toolbar (song header), Show Guitar Panel opening or raising the
    window instead of toggling it, plain-key shortcuts paused while an in-window sheet is open (Swift:
    `attachedSheet == nil`), the window title (song — artist), the speed badge tooltip, the app icon in the build
    (`ICON_BIG`, so the Windows `.exe` has one), settings folder links
    that open the folder (Swift `NSWorkspace.open`), and a test for the web-import sheet closing after a
    successful import (mutation-checked). Docs: `app/ARCHITECTURE.md` (new; the root ARCHITECTURE.md keeps
    the Swift app and points to it), README (JUCE build/test/package per OS), ROADMAP Phase 6, AGENTS.md.
  * Not done here: the swift-compat round trip on a copy of a real library (owner-run, never the live
    one; §6 hardware list), USER_GUIDE install sections per OS (the guides describe the Swift app; the
    README carries the JUCE install/build steps until the JUCE app ships a release).
  * Owns: docs; the gap fixes above touched `core/app/StudioController.*`, `gui/{DebugWalkthrough,
    AppControllerCommands,CommandRegistry,GuitarCompanionApplication}.*`, `gui/{mixer/TransportBar,
    detail/SongDetail,library/RootComponent,settings/SettingsComponent}.*`, `gui/CMakeLists.txt` (`ICON_BIG`),
    `resources/icon/AppIcon-1024.png` and their tests.

---

## 6. Risks and open verification items

**Blocking or needing an owner decision**

1. **CUDA package size.** CUDA PyTorch wheels alone are several GB once installed. A GitHub
   release asset is limited to 2 GiB, and an installer of that size is impractical. Options:
   (a) packages ship torch-cpu; the app offers "Install GPU support", which runs the bundled
   `uv` with a hash-locked CUDA requirements file into `<root>/WorkerRuntime/` (network
   access, user-initiated); (b) separate `-cuda` packages hosted outside GitHub Releases;
   (c) CUDA only for developer builds (`setup-worker --backend torch-cuda`). Recommended: (a).
   Until decided, WP20 ships torch-cpu.
2. **Licensing.** Using JUCE under AGPLv3 makes the JUCE app (everything under `app/`) an
   AGPLv3 work, while the repository and the Swift app are MIT. That means mixed licences in
   one repo and README/LICENSE wording changes. Every dependency in §1.3 is AGPL-compatible.
   The Python worker is a separate program.
3. **python-audio-separator is unverified** (not installed). Open: model availability and
   names for each catalog entry (ZFTurbo vocals v1 has no obvious torch twin; BS-Roformer-SW
   and Becruily need checking), output sample format and length equality, tqdm modules for
   cancellation, M4A decoding, Windows CUDA DLL loading in an isolated `-I` interpreter. Stems
   will not be bit-identical to the MLX ones; Studio Quality for torch may be dropped.
4. **Transcription is MLX-only** (`mlx_audio.stt`). On Windows/Linux the "Transcribe
   Vocals" button stays hidden (the worker reports `transcription: false`) unless a torch STT
   backend is added (out of scope).
5. **Strings that mention "Mac"** (e.g. the privacy text, "on this Mac") need OS-neutral
   or per-OS variants. That changes keys, so the owner must approve the new wording (en + el).

**Technical risks**

6. JUCE `8.0.18-security` with the macOS 27.2 SDK and Apple clang 21 has not been built yet
   (WP0). JUCE 9 is current; staying on 8 limits us to its maintenance tags.
7. Two physical devices for input and output (decision 21 re-decided): JUCE combines them
   internally on macOS without sample-rate conversion → possible drift and glitches. Recommend
   the same interface for input and output (as ROADMAP already advises). On Windows,
   WASAPI shared mode adds latency; ASIO needs the Steinberg SDK (licence check before
   enabling).
8. Plug-ins run in-process (the Swift app loads AUs out-of-process). A crashing plug-in
   crashes the app; scanning is isolated (WP9), but processing is not.
9. Time-stretch differences: Signalsmith latency and timbre differ from
   AVAudioUnitTimePitch. Metronome, chord guide and take alignment tests have tight
   tolerances, so the audible-clock formula must be derived from measured stretcher
   latency.
10. The built-in rig effects (Apple distortion, reverb presets) cannot be reproduced exactly;
    the presets will sound different.
11. Text folding and sorting: Foundation's `diacriticInsensitive` and
    `localizedStandardCompare` will differ slightly from utf8proc + natural sort (e.g. Greek
    final sigma, ligatures).
12. Analysis numerics: Accelerate vs pffft/loops will change floating-point rounding; Viterbi
    and tracker decisions near ties could flip. Tests carry tolerances; any re-tuning is
    recorded.
13. Decoders: MP3 sample counts (encoder delay/padding) may differ from AVAudioFile, so
    `durationSeconds` of new imports can differ by a few ms; Windows Media Foundation `.m4a`
    support and Linux FFmpeg fallback need verification (WP4).
14. Running both apps on the same library at the same time: no locking in the Swift app; last
    write wins and Swift drops unknown keys. Document "one app at a time"; the JUCE app writes
    no unknown keys (§4.2).
15. Unsigned packages: macOS Gatekeeper blocks a downloaded unsigned app (README already
    documents this for ad-hoc builds); Windows SmartScreen warns; embedded Python on macOS
    needs ad-hoc signing of every Mach-O.
16. Snapshots cannot capture native dialogs (FileChooser, OS alerts), third-party plug-in
    editors, or the macOS global menu bar. Linux snapshots need `xvfb-run`.
17. FetchContent downloads (JUCE is large) slow down fresh configures; CI caches `_deps`.
    Offline local builds need a populated `build/juce/_deps` (or `FETCHCONTENT_FULLY_DISCONNECTED`).
18. Windows paths: long paths (>260) under `%LOCALAPPDATA%\GuitarCompanion\Songs\<uuid>\stems\<uuid>\stable-backing-v1\…`
    are close to the limit only for deep user profiles; enable `longPathAware` in the app manifest.

**Needs real hardware (cannot be closed in CI)**

* Monitoring and recording latency with real interfaces on macOS (CoreAudio), Windows (WASAPI,
  optionally ASIO) and Linux (ALSA/JACK/PipeWire); multi-input channel routing; latency
  correction default.
* CUDA separation on an NVIDIA GPU (Windows and Linux); CPU separation timing on typical
  laptops (3-minute song, 6 stems).
* Third-party VST3/AU/LV2 plug-ins and their editors; HiDPI scaling on Windows/Linux.
* MLX separation through the embedded worker launched by the JUCE app on Apple Silicon
  (`GC_INTEGRATION=1` end-to-end test port).
* Swift ↔ JUCE round trip on a copy of a real, long-used library (older documents, legacy
  `isMinor` chords, analyses from version < 5).

---

## 7. Parity audit (WP21)

Every ROADMAP Phase 1–5 item, the optional web import, the lyrics and transcription features and
every Swift view, menu item and shortcut (`Sources/GuitarCompanion/**`), checked against the JUCE app.
"Test" names the Catch2 file (`app/tests/<area>/`), pytest file (`worker/tests/`) or walkthrough
snapshot (`app/tools/walkthrough/run.sh`, `<name>-{light,dark}.png`; run on macOS for this audit:
vocals and band6, 38 PNGs each). Status: ✅ same behaviour; ⚠️ differs (why); ❌ missing.

### 7.1 ROADMAP features

| Feature | JUCE location | Test / evidence | Status |
|---|---|---|---|
| **Phase 1** import (copy, sniff, decode, metadata, artwork) | `core/import/AudioImporter`, `AudioSniffer`, `AudioDecoders`, `MetadataReader`, `Artwork` | `import/AudioImporterTests`, `AudioSnifferTests`, `ArtworkTests`; `1-imported` | ⚠️ M4A/AAC need FFmpeg on Windows/Linux (WP4); MP3 durations may differ by ms (§6 #13) |
| Vocals/instrumental separation on the GPU, progress, cancel | `worker/SeparationService`, `AppController` separation; worker MLX + torch | `worker/SeparationServiceTests`, `app/AppControllerTests`, `test_engine.py`, `test_torch_backend.py`; `2-separating` | ⚠️ GPU = MLX on Apple Silicon; Windows/Linux CPU by default, CUDA via Install GPU support (untested on hardware) |
| Synchronized multitrack playback, volume/mute/solo/pan | `audio/PlaybackEngine` | `audio/MultitrackPlayerTests`, `RealtimeClockTests`, `domain/MixerStateTests`; `3b-mixer` | ✅ |
| SQLite library, shared with the Swift app | `library/LibraryStore`, `persist/SongCodec` | `library/LibraryStoreTests`, `LibraryCompatTests`, `persist/SongCodecTests`, swift-compat | ✅ (real-library round trip is owner-run, §6) |
| Export WAV/FLAC | `export/MixdownExporter` | `export/MixdownExporterTests` | ✅ |
| en/el | `support/Localization`, `resources/i18n/el.txt` | `support/LocalizationTests`, `check-localization-juce.py`; walkthrough in el and en | ✅ |
| **Phase 2** 6 stems (BS-RoFormer SW), download progress, partial cleanup | worker catalogs | `test_catalog.py`, `test_engine.py`; band6 walkthrough | ⚠️ torch backend lacks `studio-band6` and ZFTurbo vocals v1 (WP11b) |
| 4 stems HT-Demucs fast/max | worker catalogs | `test_catalog.py`, `test_integration_torch.py` | ✅ |
| Practice presets with disabled state and explanation, Custom Mix | `domain/PracticePreset`, `gui/mixer/Mixer`, `practice/QuickMixBar` | `domain/PracticePresetTests`, `gui/mixer/MixerTests`, `PracticeControlsTests` | ⚠️ the disabled preset's "Needs a … stem" hover text is not shown (JUCE popup menu items have no tooltips) |
| Waveform overview (cached), A–B by drag or `[` `]`, saved named loops | `audio/Waveform`, `practice/WaveformView`, `LoopControls`, `SavedLoops` | `audio/WaveformTests`, `gui/practice/WaveformViewTests`, `PracticeControlsTests`; `3d-loop` | ✅ |
| Speed 50–150 % without pitch change, pitch ±12 st, per song | `audio/PlaybackEngine` (Signalsmith) | `audio/PracticeTransportRateTests` | ⚠️ Signalsmith instead of AVAudioUnitTimePitch: timbre differs (§6 #9) |
| Loop crossfade, named mixes | `audio/LoopCrossfade`, `domain/PracticeData` | `audio/PracticeTransportTests`, `domain/SavedMixTests`, `app/AppControllerTests` | ✅ |
| Export variants: MP3, single stem, vocals, backing, all stems, at practice speed/pitch | `export/{MixdownExporter,ExportSelection,TimePitchRenderer}`, `gui/detail/ExportMenu` | `export/ExportOptionsTests`, `ExportSelectionTests`, `app/AppControllerMixTests`, `gui/detail/DetailViewsTests` | ✅ |
| Vocals at maximum quality (SW summed) | worker `stem_mix.py` | `test_stem_mix.py` | ✅ |
| **Phase 3** tempo/beat grid, adaptive beat tracking | `analysis/TempoEstimator`, `BeatTracker` | `analysis/AnalysisTests`, `AdaptiveBeatTests` (golden vs Swift) | ✅ |
| Key and chords with confidence (maj, min, 7, maj7, m7, sus2, sus4, slash) | `analysis/{Chromagram,KeyEstimator,ChordEstimator}` | `analysis/ChordAccuracyTests`, `ExtendedChordTests` | ⚠️ ChordBenchmarkTests not ported (needs the macOS GM bank; Swift stays the reference) |
| Chord/key/meter/tempo correction (half/double, ±1, beat 1, follow changes, key override, reset, analyse again) | `app/AppControllerAnalysis`, `practice/TempoKeyBar` | `app/AppControllerAnalysisTests`, `gui/practice/TempoKeyBarTests` | ✅ |
| Automatic meter and downbeat (eight signatures), manual grouping | `analysis/MeterEstimator`, `SongAnalysisLogic` | `analysis/MeterEstimatorTests`, `MeterModelTests` | ✅ |
| Metronome (click file shared with Swift), count-in with local tempo | `audio/ClickTrack`, `analysis/CountIn`, `PlaybackEngine` | `audio/MetronomeTests`, `analysis/MetronomeModelTests`, `SongAnalysisTests` (click names golden) | ✅ |
| Tap tempo | `analysis/TapTempo`, `practice/TempoKeyBar` | `analysis/SongAnalysisTests` (TapTempo), `CommandRegistryTests` | ✅ |
| Artist filter, shortcuts K, T, B | `library/LibraryQuery`, `gui/CommandRegistry` | `library/LibraryQueryTests`, `gui/CommandRegistryTests`, shortcut self-test | ✅ |
| Chord guide with guitar diagrams, Greek chord names | `practice/ChordGuide`, `FretDiagram`, `analysis/GuitarShape` | `gui/chordguide/*Tests`, `analysis/ChordGuideTests`, `MusicTheoryTests`; `3-loaded` | ✅ |
| **Phase 4** input device, channel, buffer size | `hosting/{AudioHost,DeviceList}`, `gui/studio/GuitarPanel` | `hosting/AudioHostTests`, `AudioDevicesTests`, `gui/studio/GuitarPanelTests`; `5-studio` | ✅ (real interfaces: §6 hardware list) |
| Monitoring with latency figure | `AudioHost::latency` | `hosting/AudioHostTests` | ⚠️ reported device latencies only (as Swift); unmeasured on real interfaces |
| Tuner (YIN, ±1 cent, A4 430–450) | `studio/PitchDetector`, `gui/studio/TunerView` | `studio/TunerTests`, `gui/studio/HostStudioAudioTests` | ✅ |
| Input meter with clipping | `gui/studio/StudioWidgets` (LevelMeter) | `gui/studio/GuitarPanelTests` | ✅ |
| Amp chain gain/EQ, drive, delay, reverb; Clean/Crunch/Lead | `studio/RigChain` | `studio/GuitarRigTests`, `GuitarPanelTests` | ⚠️ own DSP: presets sound different from Apple's units (§6 #10) |
| Effect plug-ins with their editor | `hosting/{PluginCatalog,PluginSlot,PluginScanProcess}`, `gui/studio/PluginEditorWindow` | `hosting/PluginCatalogTests`, `PluginSlotTests`, `GuitarRigPluginTests` (AULowpass, gc_test_plugin) | ⚠️ VST3/AU/LV2 instead of AU only; plug-ins run in process (§6 #8); third-party plug-ins unverified |
| Takes in time with the song at any speed/transposition; mute, volume, rename, delete | `studio/{TakeRecorder,TakeRenderer,TakeAlignment}`, `app/StudioController`, `gui/studio/TakesView` | `studio/TakeTests`, `TakeAlignmentTests`, `app/StudioControllerTests`, `gui/studio/HostStudioAudioTests`, `TakesViewTests`; walkthrough `take … burst at 3.009 s (expected 3.009 s)` | ✅ (synthetic capture; real interface §6) |
| Synthetic take 75 % / −2 st lands within 3 ms | `studio/TakeRenderer` | `studio/TakeTests` (75 %/−2 st), `app/StudioControllerTests` (synthetic take) | ✅ |
| No recording while looping | `domain/PracticeSessionState`, `StudioController` | `domain/PracticeSessionStateTests`, `StudioControllerTests`; `3d-loop` | ✅ |
| Practice statistics (week, 7 days, streak, top songs) | `domain/PracticeStats`, `StudioController`, `gui/library/Statistics` | `domain/PracticeStatsTests`, `gui/statistics/StatisticsTests`, `StudioControllerTests` + `HostStudioAudioTests` (practice time with and without a device); `6-statistics`, `stats week=17s` | ✅ |
| Save Takes and Remove… | `library/LibraryManager` backup, `gui/library/SongList` | `library/LibraryManagerTests`, `gui/library/LibraryViewsTests` | ✅ |
| **Phase 5** self-contained worker (relocatable CPython, locked hashes, empty env) | `scripts/bundle-worker.py`, `WorkerLocator` | `app/packaging/tests`, `scripts/test-release-juce.py`, `juce-release.yml` | ✅ |
| Packages | `scripts/build-juce-app.sh` (dmg, Inno Setup, AppImage) | `juce-release.yml` | ⚠️ unsigned (ad-hoc on macOS); no Developer ID/notarization path for the JUCE app; Linux needs glibc ≥ 2.39. Windows installer wizard in English and Greek (closed in the final pass: Inno Setup's unofficial `Greek.isl`, is6 branch, pinned by commit + SHA-256, chosen from the Windows UI language; `app/packaging/tests` checks the pin, the build log lists both language files) |
| App icon | `juce_add_gui_app` `ICON_BIG` (`app/resources/icon/AppIcon-1024.png`), AppImage icon | `gui/platform/InfoPlistTests` (bundle icon) | ✅ closed in WP21: the build had no icon (the Windows `.exe` showed none; macOS got one only from the packaging script) |
| User guide en/el | `docs/USER_GUIDE*.md` | – | ⚠️ describes the Swift app; JUCE install steps are in the README |
| **Optional** web import (yt-dlp, permission, argv only) | `import/URLDownloader`, `app/AppControllerImport`, `gui/library/WebImportDialog` | `import/URLDownloaderTests`, `app/AppControllerImportTests` (incl. the sheet closing after success), `gui/library/RootComponentTests` | ✅ |
| Lyrics: LRC/TXT import, LRCLIB search, reader, songbook | `analysis/Lyrics`, `import/LyricsSearch`, `gui/lyrics/*` | `analysis/LyricsTests`, `import/LyricsSearchTests`, `gui/lyrics/*Tests`; `lyrics`, `lyrics-editor`, `songbook`, `songbook-focus` | ✅ |
| Transcription (timed lyrics from vocals) | `worker` MLX Cohere / torch Whisper, `LyricsEditor` | `test_transcription.py`, `test_whisper_transcription.py`, `analysis/TranscriptionTests`, `gui/lyrics/LyricsEditorTests` | ⚠️ offered only when the worker reports the capability; Whisper small on torch (lower Greek quality) |
| Studio Quality | worker `studio.py` | `test_studio.py`, `test_integration_torch.py` | ⚠️ torch: `studio-vocals`, `studio-band4` only (Becruily guitar does not load in audio-separator 0.49.1) |
| Vocal leveling, steady backing | `audio/{VocalLeveler,BackingStabilizer}`, `AppControllerMix` | `audio/VocalLevelerTests`, `BackingStabilizerTests`, `app/AppControllerMixTests`; `3b-vocal-leveling` | ✅ |
| Settings (language, appearance, AI engine, models, library, privacy) | `gui/settings/SettingsComponent`, `persist/*Settings` | `gui/settings/SettingsComponentTests`, `persist/AppLanguageTests`, `AppearanceSettingsTests`; `7-settings` | ✅ (plus audio device, engine/processor, GPU support rows) |
| Shortcuts (Space, ⌘., ←/→, `[ ] \ - = K T B R`, ⇧⌘F, ⇧⌘G, ⌘O, ⇧⌘O, ⌘,) | `gui/CommandRegistry`, `AppControllerCommands` | `gui/CommandRegistryTests`, `app/AppControllerCommandsTests`, shortcut self-test (`all shortcuts passed`) | ✅ (final pass: the self-test's intermittent "Cannot focus text field" / Space failures came from racing the OS's asynchronous window activation and the late start of the audio device; keys and typing now wait for the active window and the focused field, the Space checks wait for the playhead to move, and a timeout logs playback/clock/focus state (`gui/DebugAutomationTests`); 16 consecutive alternating vocals/band6 walkthroughs green locally on the final build, CI walkthroughs green) |
| Swift preferences import, microphone permission, window state | `gui/platform/*` | `gui/platform/*Tests` | ✅ |

### 7.2 Swift views, menus and app behaviour

Checked file by file (`RootView`, `SongDetailView`, `PracticeView`, `MixerView` incl. TransportBar and
SettingsView, `StudioViews`, `LyricsView`, `LyricsEditor`, `ChordGuideView`, `Theme`, `GuitarCompanionApp`,
`AppModel*`, `StudioModel`). Everything not listed here is ✅ with a component test (the test files
named in §7.1 and `gui/{library,detail,practice,mixer,lyrics,chordguide,statistics,studio,settings}/*Tests`).

| Swift | JUCE | Status |
|---|---|---|
| Toolbar "Guitar" button (RootView) | `SongDetail` header `detail.guitar`, icon only like a macOS toolbar item (`DetailViewsTests`) | ✅ closed in WP21 (song header only; the statistics and empty views reach the window through ⇧⌘G / the Playback menu) |
| Show Guitar Panel opens or raises the window | `AppControllerCommands` + `onShowGuitarPanel` (`AppControllerCommandsTests`) | ✅ closed in WP21 (it toggled) |
| No playback shortcuts while a sheet is attached | `CommandState::sheetPresented` (`CommandRegistryTests`, `AppControllerCommandsTests`) | ✅ closed in WP21 (command-key shortcuts still act, like menu key equivalents) |
| Window title = song title, subtitle = artist | `RootComponent::updateWindowTitle` "Title — Artist" (`RootComponentTests`) | ✅ closed in WP21 |
| "Input on" with `mic.fill` in orange | `TransportBar` `inputOn` IconButton (`TransportBarTests`, `transport-input-on` snapshot) | ✅ closed in WP21 |
| Speed badge `.help("Playback speed")` | `TransportBar::tooltipAt` (`TransportBarTests`) | ✅ closed in WP21 |
| Models/Library folder links open the folder | `SettingsContext::open` (`SettingsComponentTests`) | ✅ closed in WP21 (they revealed it) |
| `debugRecordSynthetic` + `take …` line | `StudioController::recordSyntheticTake`, `DebugWalkthrough` | ✅ closed in WP21 |
| Sheets (song info, web import, lyrics editor) | in-window overlays | ⚠️ accepted (no window-modal sheets in JUCE) |
| Take dates | `YYYY-MM-DD HH:MM` | ⚠️ accepted (no localized date styles) |
| "Audio Unit" section | "Effect Plug-in" (+ Scan, generic editor when a plug-in has none) | ⚠️ accepted (VST3/AU/LV2) |
| SF Symbols, spinners | drawn glyphs; "Saving take…"/"Downloading…" texts instead of spinners | ⚠️ cosmetic |
| Chord guide ViewThatFits in focus mode | large → regular → stacked (Swift large → stacked) | ⚠️ deliberate, tested |
| Decimals, weekday names, transcription language names | follow the app language / endonyms | ⚠️ accepted (WP16) |
| Reduce motion | none | ⚠️ JUCE exposes no such setting |
| Standard macOS menus (New Window ⌘N, Close ⌘W, View/Window/Help), 1180×680 minimum | File + Playback menus, Settings in the app menu; one window, 800×520 minimum | ⚠️ single-window app; not needed for the features |
| Return in the web-import sheet triggers Import from any control | only from the address field | ⚠️ minor |
| Return in the remove-song confirmation | `Dialogs::ask` binds Return to the first button (Remove) | ⚠️ SwiftUI's default for a destructive alert button is unverified |
| Accessibility: knob titles, tone `isSelected`, LevelMeter/CentsGauge values, take mute/volume labels, lyric rows as buttons, chord guide Now/Next, statistics texts | `gui/Accessibility` (value handlers and invisible `Element`s over painted parts): titled knobs/sliders with their value text, icon-only buttons named by their help, pickers and fields by their labels, song rows, checked tone/goal buttons; handlers for LevelMeter, CentsGauge, FretDiagram, MetronomeLights, WaveformView (+ adjustable loop handles), ChordGuide Now/Next, lyric rows (buttons that seek, sounding one selected) and the statistics tiles/chart/songs (`gui/accessibility/*Tests`, incl. audits of every view in en/el for unnamed controls) | ✅ closed in the final pass (verified through JUCE's handlers in tests, not with VoiceOver/Narrator by hand) |

### 7.3 Summary

* §7.1: 45 features — 32 ✅, 13 ⚠️, 0 ❌. §7.2: 19 rows — 9 ✅ (8 closed in WP21, accessibility in the final pass), 10 ⚠️, 0 ❌.
* No ❌ remains. Final pass (`feature/juce-port-final`): accessibility, the shortcut self-test race, the Greek
  Windows installer.
* Remaining verification on real hardware/systems (ROADMAP Phase 6): audio interface latency and channel
  routing, separate input/output device drift, CUDA install and separation, third-party plug-ins and editors,
  Linux distributions with glibc ≥ 2.39 only, MLX separation through the JUCE app's embedded worker, the
  Swift ↔ JUCE round trip on a copy of a real library.

## 8. Visual fidelity (look pass)

### 8.1 Phase A — shell, typography, palette, controls (`feature/juce-port-look`)

* `gui/Typography`: the OS UI typeface (macOS `.AppleSystemUIFont` → SF, Windows Segoe UI Variable/Segoe UI,
  Linux the fontconfig `sans-serif` match with Noto Sans/Cantarell/DejaVu fallbacks) and the SwiftUI text
  styles as points. On macOS the size-specific SF tracking AppKit applies is matched with a kerning factor
  calibrated once per size/weight against `NSFont` (`platform/NativeText`).
* Palettes follow the macOS 27 semantic colours (measured with an `NSColor` probe and on Swift snapshots);
  list selection is system blue, the teal tint stays where Swift uses it (sidebar icons, prominent buttons,
  switches, segments, pop-up badges).
* `GcLookAndFeel` draws macOS-style push/pop-up buttons, switches, checkboxes, menus, overlay scrollbars and
  rounded fields with the UI typeface.
* macOS window: full-size content with a transparent, hidden title bar (`platform/WindowChrome_mac.mm`);
  the traffic lights sit in the 52 pt toolbar band drawn by JUCE (sidebar toggle, list title + sort, detail
  guitar button); the band drags and double-clicks like a title bar. Windows/Linux keep the native title bar.
* Debug builds configured with `-DGC_DEV_WORKER_PYTHON=<python>` write `worker-python.txt` next to the
  executable (`Contents/MacOS` on macOS) via `file(GENERATE)` in `gui/CMakeLists.txt`.
* Deviations: no `NSVisualEffectView` vibrancy; the sidebar uses the measured exact colours. The song list
  keeps a visible search field under the toolbar (Swift's `.searchable` sits in the toolbar), so rows start
  42 pt lower. The dark detail backdrop (#262626) is estimated, not measured. Practice, mixer, studio and
  detail views keep their own sizes (phase B); they pick up the UI typeface through the default sans-serif.

### 8.2 Phase B — views, controls, measured colours (`feature/juce-port-look-b`)

* Method: the Swift debug walkthrough (`-GCDebugRoot` in a temp root, stub worker) with the live window
  captured from outside every 0.5 s (`CGWindowListCreateImage` by window number; composited, so it shows
  the real control tints, which `cacheDisplay` snapshots do not), against `GC_WALKTHROUGH_MODE=band6`
  JUCE snapshots; side-by-side PNGs per state, en/el, light/dark.
* Measured colours: dark detail backdrop **#28282b** (active and inactive; was the #262626 guess), dark cards
  #1e1e1e; light active backdrop #f1f1f0. `Theme::secondary (component, opacity)` multiplies the secondary
  label alpha like SwiftUI `Color.secondary.opacity(x)` (several views used `withAlpha`, which dropped the
  label's own alpha and drew fills too dark).
* Text styles everywhere (`Typography::font (TextStyle…)` or point sizes); no view builds fonts from JUCE
  heights any more except the monospaced and the chord-guide metrics.
* Controls: `practice::IconButton` gained menu indicators (borderless chevron; bordered pull-down with the
  tinted 16 pt chevron badge — Export, key, mix preset, count-in) and white content on the tint when a
  bordered toggle is on (Click). `practice::Stepper` is the stacked NSStepper (transpose, A4 reference,
  latency). `practice::ChoiceButton` is the plain tinted/grey choice of the preset row and the guitar tones.
  Linear progress bars are the 6 pt macOS capsule; the lyrics Auto-scroll is a small switch; the display
  picker is the 20 pt segmented bezel; sheets use 22 pt fields and natural-width buttons.
* Detail header: Export pull-down with badge, ⋯ options pull-down, Focus Mode with its icon; the duplicate
  guitar button is gone (the toolbar has it). Separation setup uses the wand Separate button and the
  disclosure chevron; progress follows `SeparationProgressView` (14 pt rows, callout stage line, regular
  Cancel). Guitar window: guitars icon, tilted tuning fork, plain white-knob sliders.
* Walkthrough: the mixer snapshots are taken unscrolled (like Swift), and the loop stays cleared after the
  synthetic take (the Swift log shows `loop=none`).
* Deviations: no sidebar vibrancy. JUCE paints an opaque peer; an `NSVisualEffectView` behind it would need a
  non-opaque window and per-frame transparent regions in the JUCE renderer, would not show in snapshots, and
  only the active dark sidebar differs (#444446 over the wallpaper), so the measured colours stay. Swift's
  rounded design (`.rounded`) for chord/lyric text is drawn with SF (no rounded system face via JUCE).
  Badges are teal as in the live app (system blue in Swift's own `cacheDisplay` snapshots only). Remaining
  offsets: a few points of vertical drift in the practice card, the list keeps its search field.
