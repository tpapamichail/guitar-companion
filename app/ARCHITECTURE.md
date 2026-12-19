# Architecture of the JUCE app

The cross-platform Guitar Companion (macOS arm64, Windows x64, Linux x64) is a
JUCE 8 C++20 application with the same Python worker as the Swift app. It reads
and writes the same library, so either app can open it (one at a time). The
Swift app and its architecture ([`../ARCHITECTURE.md`](../ARCHITECTURE.md))
stay in the repository while both apps exist. How the port was planned, the
work packages and the parity audit are in
[`docs/JUCE_PORT_PLAN.md`](../docs/JUCE_PORT_PLAN.md) (§7 lists every Swift
feature with its JUCE location and test).

```
┌──────────────────────── GuitarCompanion (JUCE 8, C++20, AGPL-3.0) ────────────────────────┐
│ gui/ (gc_ui + executable)                                                                  │
│   GuitarCompanionApplication · MainWindow · RootComponent (sidebar, song list, detail,     │
│   sheets) · SongDetail (setup/progress, PracticeView, Mixer, TakesView) · TransportBar ·   │
│   PracticeDisplay (chord guide, lyrics, songbook) · Statistics · GuitarWindow · Settings   │
│   Theme + GcLookAndFeel (light/dark) · CommandRegistry (menus, shortcuts)                  │
│   StudioRuntime (owns AudioHost, PluginCatalog, StudioController, windows)                 │
│   DebugWalkthrough + ShortcutSelfTest (debug builds) · platform/ (macOS preferences import,│
│   microphone permission, window state)                                                    │
├────────────────────────────────────────────────────────────────────────────────────────────┤
│ hosting/ (gc_hosting)                                                                      │
│   AudioHost: one AudioDeviceManager, one callback = PlaybackEngine + RigChain + plug-in    │
│   slot + take recorder + tuner FIFO · DeviceList · PluginCatalog (VST3, AU on macOS, LV2   │
│   on Linux; scans in a child process) · PluginSlot · AudioThreadHandoff                    │
├────────────────────────────────────────────────────────────────────────────────────────────┤
│ core/ (gc_core: no GUI or hosting headers, CTest CheckCoreIncludes)                        │
│   domain  persist  library  import  process  worker  audio  analysis  export  studio  app │
│   app/AppController (port of AppModel) · app/StudioController (port of StudioModel)        │
└───────────────────────────────────────────┬────────────────────────────────────────────────┘
                                            │ stdin/stdout JSON Lines v1 (docs/WORKER_PROTOCOL.md)
┌───────────────────────────────────────────▼────────────────────────────────────────────────┐
│ gc_worker (Python 3.12, uv) → engine → mlx_backend (Apple Silicon) | torch_backend (all OS) │
└─────────────────────────────────────────────────────────────────────────────────────────────┘
```

## Layers

* **core** holds every rule that can be tested without a window or a device:
  the domain model and its Swift-compatible JSON codec, the SQLite library,
  import and decoding, child processes and the worker client, the playback
  engine, analysis, export and the studio DSP. `AppController` and
  `StudioController` are the non-GUI ports of the Swift `AppModel` and
  `StudioModel`. All their public methods run on the message thread; blocking
  work goes through an `Executor` (a `juce::ThreadPool` in the app, a manual
  queue in tests) and results come back as posted callbacks, guarded by
  generation counters so stale results are dropped.
* **hosting** owns the audio device and plug-ins. The studio reaches it only
  through the `StudioAudio` seam (`gui/studio/HostStudioAudio`), so
  `StudioController` stays in core and is tested with a fake.
* **gui** wires state to components. Components listen to the controllers
  (`AppController::Listener`, `StudioController::Listener`) and to the
  language (`Localization::Listener`) and never touch the library, worker or
  engine directly. Commands (menus and shortcuts) go through
  `CommandRegistry` + `AppControllerCommands`.

## Threads

* Message thread: controllers, components, `PlaybackEngine` requests, 30 Hz UI
  timer (`dispatchNotifications()`, tuner poll).
* Audio thread: one device callback renders the song (one frame counter for
  every lane, decision 9), mixes in the guitar rig, feeds the take recorder
  (lock-free FIFO, writer thread) and the tuner FIFO. No locks or allocation;
  plug-in and recorder swaps go through `AudioThreadHandoff`.
* Background: the executor pool (import, separation client, analysis, click
  files, waveforms, leveling, backing, export, yt-dlp, LRCLIB, take rendering,
  plug-in scans), the worker's reader thread.

## Decisions re-evaluated for the port

The 31 decisions of the Swift app were each kept, adapted, dropped or
re-decided (full table: plan §3). The ones that changed:

| # | JUCE port |
|---|---|
| 1 | CMake + Ninja + Apple clang/MSVC/gcc instead of SwiftPM; `juce_add_gui_app` builds the bundle; no Xcode. |
| 9 | No player nodes: one render callback reads every lane at one shared frame index, so alignment holds by construction (phase-cancelling tests kept). |
| 13 | One Signalsmith Stretch after the submix; bypassed bit-exact at speed 1, pitch 0 on a device at the song's rate. The playhead counts consumed song frames; the audible clock subtracts the limiter and device latency. Any song rate plays on any device rate. |
| 14 | Loops wrap the shared frame from B to A inside the callback, with the same 15 ms equal-power tails precomputed per lane. |
| 16 | Dropped: the position advances only through rendered frames and survives device restarts. |
| 17 | Worker environment per OS (Windows adds `USERPROFILE`, `APPDATA`, `LOCALAPPDATA`, `SYSTEMROOT`, `-X utf8`); `TORCH_HOME=<Models>/torch` everywhere. |
| 18, 27 | FFmpeg and yt-dlp are looked up in fixed per-OS folders, never `PATH`; run with argv arrays (reproc++; on Windows one quoted command line for `CreateProcessW`, no `cmd.exe`). |
| 19 | Analysis in C++ with pffft (magnitudes scaled to match vDSP); results checked against Swift golden files. |
| 21 | Re-decided: one `AudioDeviceManager` and one callback render player and rig; take alignment uses the engine's render clock as the capture clock. Two physical devices are driven without drift compensation (documented risk). |
| 22 | Same formula in capture-clock samples instead of host time. |
| 25 | The embedded runtime is built by `scripts/bundle-worker.py` on every OS; Windows/Linux ship torch-cpu and can install CUDA wheels in the app ("Install GPU support"). |
| 3, 4, 12, 28, 31 | Worker backends: MLX (Apple Silicon, default there) and PyTorch via python-audio-separator (all OSes). Catalogs per backend; ZFTurbo vocals v1 and `studio-band6` are MLX-only. Transcription: Cohere on MLX, Whisper small on torch; offered only when the worker reports the capability. |

Toolchain notes of the Swift app (SwiftPM #10557, the `@State` macro) do not
apply here.

## Persistence

The library format is a contract with the Swift app (plan §4): the same SQLite
schema and statements, the same `Song` JSON document (the JUCE app writes no
keys the Swift decoder does not know), the same file layout under
`Songs/<UUID>/`, and the same click-file names. `app/tools/swift-compat`
decodes C++-written documents and libraries with the real Swift types and
produces the golden files the C++ tests read. Settings that are not part of
the library live in `<root>/settings.json` (Swift `UserDefaults` keys plus
`workerBackend`, `workerDevice`, `audioDevice`, `mainWindow`); on macOS the
Swift preferences are imported once.

Data root: `~/Library/Application Support/GuitarCompanion` (macOS),
`%LOCALAPPDATA%\GuitarCompanion` (Windows),
`$XDG_DATA_HOME/GuitarCompanion` or `~/.local/share/GuitarCompanion` (Linux).

## Testing

`scripts/test-juce.sh` configures, builds and runs the CTest checks, the
Catch2 suite (`gc_tests`, one binary, random order), swift-compat (macOS), the
localisation check and the worker pytest suite. Components render headless to
PNG for snapshot tests (`GC_SNAPSHOT_DIR`). `app/tools/walkthrough/run.sh`
runs the debug app's shortcut self-test and UI walkthrough on a synthetic
song with a stub worker. Hardware-dependent behaviour (real interfaces, CUDA,
third-party plug-ins) is listed in ROADMAP Phase 6.
