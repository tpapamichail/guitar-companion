# Architecture

This document describes the Swift app. The cross-platform JUCE port
(macOS, Windows, Linux) in `app/` is described in
[`app/ARCHITECTURE.md`](app/ARCHITECTURE.md); both share the worker and the
library format.

```
┌───────────────────────── Guitar Companion.app (Swift 6) ─────────────────────────┐
│ GuitarCompanion (SwiftUI shell)                                                   │
│   AppModel (@Observable, @MainActor) — wires services, exposes UI state           │
│   StudioModel (@Observable) — guitar input, tuner, take recording, statistics     │
│   Views: Sidebar · SongList · SongDetail (SeparationSetup/Progress, Practice,     │
│          Mixer, Takes) · Statistics · Guitar window (input, tuner, effects) ·     │
│          TransportBar · Settings      Resources: en / el Localizable.strings      │
├───────────────────────────────────────────────────────────────────────────────────┤
│ GuitarCompanionCore (no UI, fully unit-tested)                                    │
│   Domain     Song, StemKind, MixerState (mute/solo/gain rules), ModelSelection,   │
│              PracticePreset, LoopRegion, SavedLoop, PracticeSettings              │
│   Import     AudioImporter (validate → sniff → decode → metadata → managed copy), │
│              URLDownloader (optional, user-installed yt-dlp, argv only)           │
│   Library    LibraryStore (SQLite), LibraryManager (safe file ops),               │
│              LibraryQuery (search/sort/sections), SeparationService               │
│   Worker     WorkerProtocol (JSON Lines), WorkerClient (actor, child process),    │
│              WorkerLocator (launch config, minimal env)                           │
│   Audio      MultitrackPlayer (AVAudioEngine, sample-aligned transport, loops,    │
│              speed/pitch), Waveform (Accelerate peak decimation)                  │
│   Analysis   TempoEstimator, KeyEstimator, ChordEstimator (Accelerate),           │
│              SongAnalysis (detected + user corrections), TapTempo, ClickTrack     │
│   Studio     PitchDetector (YIN) + TunerStream + TunerReading, GuitarRig          │
│              (own AVAudioEngine: input → EQ → drive → delay → reverb → AU),       │
│              RigSettings, AudioDevices (Core Audio), TakeRecorder, TakeRenderer   │
│   Export     MixdownExporter (Accelerate, two-pass clip protection, WAV/FLAC/MP3, │
│              optional speed/pitch via TimePitchRenderer), ExportSelection         │
└──────────────────────────────────────┬────────────────────────────────────────────┘
                                       │ stdin/stdout JSON Lines (docs/WORKER_PROTOCOL.md)
┌──────────────────────────────────────▼────────────────────────────────────────────┐
│ gc_worker (Python 3.12, isolated uv venv, child process)                          │
│   server (dispatch, one long-lived job thread) → engine (model lifecycle, output contract)   │
│   → mlx_backend (only module touching mlx-audio-separator) → MLX / Metal GPU       │
└───────────────────────────────────────────────────────────────────────────────────┘
```

## Decisions

| # | Decision | Why |
|---|----------|-----|
| 1 | **Swift Package instead of an Xcode project**; `scripts/build-app.sh` assembles the `.app` | The development Mac has only the Command Line Tools. SwiftPM builds, tests and bundles without Xcode; an Xcode project can be added later without code changes. |
| 2 | **SQLite (system `SQLite3`) instead of SwiftData** | SwiftData's macros need the Xcode toolchain plugins. One JSON document per song plus indexed columns keeps the schema flexible and migration-free for now. All SQL uses bound parameters. |
| 3 | **Python worker as a child process** speaking JSON Lines | MLX separation lives in Python. Process isolation keeps crashes and memory out of the app; JSON Lines is debuggable by hand. |
| 4 | **Curated model catalog in the worker** | The UI shows only modes and quality presets a model really produces. MVP ships one MLX-native model (no PyTorch needed); see ROADMAP for 4- and 6-stem models. |
| 5 | **One model resident at a time** | Bounds unified-memory use on 24 GB; models are swapped, never stacked. |
| 6 | **Cooperative cancellation via the library's `tqdm` loops** | The only interruption points inside the separator; cancellation lands between chunks (sub-second). Output folders are removed on cancel/failure. |
| 7 | **`normalization_threshold = 1.0`** | The separator's default (0.9) rescales each stem independently, which changes the vocal/band balance. 1.0 only attenuates a stem that would clip. |
| 8 | **Managed copy of imported audio** | The library stays valid if the user moves or deletes the original, and the original is never touched. Paths stored relative to the song folder; resolved paths that escape it are rejected. |
| 9 | **Transport never pauses nodes individually** | Every play/seek/resume stops all player nodes, schedules all stems from one frame and starts them at one shared `AVAudioTime`. Verified with phase-cancelling stems in offline rendering. |
| 10 | **Container sniffing before decode** | CoreAudio "decodes" random bytes as MPEG audio when it finds a stray frame sync; the importer requires a known signature first. |
| 11 | **Exports use a static gain, not a limiter** | Transparent when the mix fits; when it would clip, one gain keeps the peak at −0.18 dBFS and the user is told by how much. |
| 12 | **BS-RoFormer SW for 6 stems, converted once** | The only verified 6-stem model in the separator catalog with a guitar stem. The checkpoint is converted to safetensors on first load (`save_converted_safetensors`); later loads never import PyTorch. PyTorch is an optional `convert` extra so the converter can be dropped. |
| 13 | **One `AVAudioUnitTimePitch` after the submix** | Speed and pitch act on the summed stems, so stems cannot drift apart. The playhead is derived from output frames × rate (re-anchored on each rate change), because the time-pitch unit reads ahead of what is heard. `reset()` on every start/seek drops stale audio. |
| 14 | **Loops are scheduled, not seeked** | An A–B loop schedules identical segments on every node (~30 s of look-ahead, topped up on `.dataConsumed`), so every pass stays sample-aligned. Verified with phase-cancelling stems across loop boundaries. |
| 15 | **Failed or cancelled model downloads leave nothing behind** | The engine diffs the model folder before and after a load and removes new partial files, so a retry starts clean. |
| 16 | **Playhead uses the host clock in realtime** | The engine's render time disappears when macOS stops the engine for a device change; host time keeps running, so the player resumes at the right frame. |
| 17 | **Worker `HOME` is `WorkerHome/` in the app folder** | MLX helpers write tuning and conversion caches under `$HOME`; they stay with the app's data and are removed with it. Demucs conversions go to `Models/demucs-mlx`. |
| 18 | **MP3 through FFmpeg, optional** | macOS has no MP3 encoder. FFmpeg is found only in fixed install locations and run with an argument array; WAV/FLAC need nothing extra. |
| 19 | **Music analysis in Swift with Accelerate, not in the worker** | No extra Python dependencies (librosa would pull numba/scipy); it is unit-tested with synthetic signals and runs without the worker. BeatTracker uses overlapping six-second autocorrelations and dynamic programming to track local periods and beat positions from spectral flux. Weak evidence falls back to a global period and phase search. MeterEstimator correlates drum and bass attacks and chord changes against accent patterns at each bar offset. It tests up to three subdivisions per pulse and defaults to uncertain 4/4. Key and chords share chroma from interpolated spectral peaks, with partial suppression and a track-wide tuning estimate. Key uses Krumhansl–Kessler profiles. Chord detection matches compressed chroma against 84 major, minor, seventh and suspended templates. Viterbi smoothing weights each beat by its frame count. The lowest spectral peak helps distinguish suspended chords and adds a slash bass after 300 ms of stable evidence. Older analyses decode the legacy isMinor flag and are recomputed on load. |
| 20 | **The metronome is a click-track file scheduled like a stem** | It inherits sample-accurate sync, loops, crossfades and speed changes for free. The stored click times, meter, grouping and downbeat drive the waveform, lights and click cache key. The click rate can be a multiple of the displayed BPM in eighth-note meters. Count-in uses the local tempo at the scheduled start, including loop entry. A manual BPM selects a fixed grid. |
| 21 | **The guitar rig runs on its own `AVAudioEngine`** | On macOS an engine's input and output share one device unit (verified), so the rig cannot be bolted onto the player's engine without forcing both onto the interface. Both engines are clocked by host time, which is what aligns recordings. The player keeps working with no input device. |
| 22 | **Takes are song-length files played as extra lanes** | A take is rendered once into song time (undo practice speed with 1/rate, undo transposition, resample to the stems' rate, pad to the song length). Playback then reuses the stem scheduler, so takes stay sample-aligned through seeks, loops and speed changes. Alignment: song time of the first captured sample = song time at record start + (capture host time − input latency − output latency − user correction − start host time) × rate. Any transport change ends the take. |
| 23 | **Recording is disabled while an A–B loop is active** | A looped take would need one file per pass; the user clears the loop to record. |
| 24 | **Practice time counts transport playing time only** | Sessions close on song change, a pause > 30 min or quit; sessions < 10 s are dropped. Stored in a `practice_sessions` SQLite table, never sent anywhere. |
| 25 | **Embedded runtime = uv's python-build-standalone + locked wheels** | Relocatable by design (`@executable_path` install names), no build-machine paths, identical package versions to development (`uv export --locked`, `--require-hashes`). The locator prefers it over a development venv. |
| 26 | **Re-signing updates wheel RECORD hashes for Mach-O files only** | `mlx-audio-io` verifies its extension against `RECORD`; codesigning legitimately changes the bytes. Limiting the refresh to Mach-O keeps every other modification detectable. |
| 27 | **Web import shells out to a user-installed yt-dlp** | Keeps a fast-moving downloader out of the bundle and its licence/maintenance out of the app. Argument array, `--ignore-config`, no cookies or credentials, output path must stay inside a temporary folder, explicit permission confirmation. |
| 28 | **Vocals at maximum quality = BS-RoFormer SW mixed down to two stems** | Reuses the 6-stem model already on disk instead of adding a download; summing the model's own non-vocal stems keeps vocals + instrumental consistent with the 6-stem result. The mix is attenuated only when it would clip, matching the separator's threshold. |
| 29 | **All jobs on one worker thread** | MLX streams are thread-local: a model loaded on one thread failed on the next job's thread (`There is no Stream(gpu, 0) in current thread`), which broke every second separation with the same model in one worker session. |
| 30 | **Vocal leveling renders a copy offline instead of a realtime compressor** | Apple's AUDynamicsProcessor held a fixed ~1.8:1 ratio (20 dB of phrase difference stayed 11 dB whatever the settings). Offline leveling can look ahead (no pumping), gate pauses and breaths, and is unit-testable; the player swaps the vocals lane's file without losing position. The stem itself is never modified. |
| 31 | **Opt-in Studio Quality** | Run models sequentially on a common stereo 44.1 kHz float mix. Average two SW estimates after undoing a channel swap and a half-stride time shift. Combine this reference with Kim vocals, then run HT-Demucs FT and, for six tracks, Becruily guitar on the vocal-reduced mix. A stereo-linked spectral mask attenuates disputed bins by up to 12.5%. Vocals and guitar use 25% specialist weight, drums and bass 75%. Piano uses the averaged SW estimate. Subtraction assigns the residual to instrumental or other so the stems sum to the decoded mix. |

## Data layout

```
~/Library/Application Support/GuitarCompanion/
  library.sqlite
  Models/                         model weights (downloaded on demand)
  Logs/worker.log                 worker stderr
  Songs/<uuid>/source.<ext>       managed copy of the import
  Songs/<uuid>/artwork.<png|jpg>
  Songs/<uuid>/stems/<job-id>/    vocals.wav, instrumental.wav or the 6 stems (lossless)
  Songs/<uuid>/waveform-<job-id>.json   cached overview peaks
  Songs/<uuid>/click-<hash>.wav    metronome track for the current beat grid
  Songs/<uuid>/takes/<take-id>.wav recorded takes (mono, 24-bit, song length)
```

Guitar rig settings and the tuner reference are stored in the app's user
defaults (no credentials).

## Extension points (Phase 2+)

* **More models**: add `ModelSpec` entries (4-stem Demucs, faster/higher-quality
  tiers); `StemKind`, presets, the mixer and export handle any stem set.
* **Guitar input (Phase 4)**: implemented as a separate engine (decision 21);
  more built-in effects go into `GuitarRig.connectChain()`.

## Toolchain notes (Command Line Tools only)

* Swift 6.4 looks for testing libraries under the Xcode directory layout
  ([SwiftPM #10557](https://github.com/swiftlang/swift-package-manager/issues/10557)).
  On affected installations, the build and test scripts point SwiftPM
  at local links under `.build/CommandLineTools`. Packaging removes the
  extra runtime search path before signing. Other toolchains use their
  default developer directory.
* `swift test` may fail to find the swift-testing macro plugin intermittently;
  `scripts/test.sh` passes `-plugin-path` explicitly.
* On the macOS 27 SDK `@State` is a macro whose plugin ships only with Xcode.
  Views use an explicit `State(initialValue:)` stored property instead
  (`@Observable` and `@Environment` work).
