# Architecture

```
┌───────────────────────── Guitar Companion.app (Swift 6) ─────────────────────────┐
│ GuitarCompanion (SwiftUI shell)                                                   │
│   AppModel (@Observable, @MainActor) — wires services, exposes UI state           │
│   Views: Sidebar · SongList · SongDetail (SeparationSetup/Progress, Mixer) ·      │
│          TransportBar · Settings      Resources: en / el Localizable.strings      │
├───────────────────────────────────────────────────────────────────────────────────┤
│ GuitarCompanionCore (no UI, fully unit-tested)                                    │
│   Domain     Song, StemKind, MixerState (mute/solo/gain rules), ModelSelection    │
│   Import     AudioImporter (validate → sniff → decode → metadata → managed copy)  │
│   Library    LibraryStore (SQLite), LibraryManager (safe file ops),               │
│              LibraryQuery (search/sort/sections), SeparationService               │
│   Worker     WorkerProtocol (JSON Lines), WorkerClient (actor, child process),    │
│              WorkerLocator (launch config, minimal env)                           │
│   Audio      MultitrackPlayer (AVAudioEngine, sample-aligned transport)           │
│   Export     MixdownExporter (Accelerate, two-pass clip protection, WAV/FLAC)     │
└──────────────────────────────────────┬────────────────────────────────────────────┘
                                       │ stdin/stdout JSON Lines (docs/WORKER_PROTOCOL.md)
┌──────────────────────────────────────▼────────────────────────────────────────────┐
│ gc_worker (Python 3.12, isolated uv venv, child process)                          │
│   server (dispatch, one job thread) → engine (model lifecycle, output contract)   │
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

## Data layout

```
~/Library/Application Support/GuitarCompanion/
  library.sqlite
  Models/                         model weights (downloaded on demand)
  Logs/worker.log                 worker stderr
  Songs/<uuid>/source.<ext>       managed copy of the import
  Songs/<uuid>/artwork.<png|jpg>
  Songs/<uuid>/stems/<job-id>/    vocals.wav, instrumental.wav (lossless)
```

## Extension points (Phase 2+)

* **More stems**: add `ModelSpec` entries (4-stem Demucs, 6-stem BS-RoFormer-SW);
  `StemKind`, the mixer and export already handle any stem set.
* **Speed / pitch**: insert one `AVAudioUnitTimePitch` between the submix and the
  limiter — after the sum, so stems cannot drift apart.
* **Loops**: `MultitrackPlayer` schedules segments from a frame; an A–B loop is a
  segment end plus reschedule at the shared start time.
* **Guitar input (Phase 4)**: a separate input chain on the same engine
  (`inputNode` → effects → main mixer); the stem graph is unchanged.

## Toolchain notes (Command Line Tools only)

* `swift test` may fail to find the swift-testing macro plugin intermittently;
  `scripts/test.sh` passes `-plugin-path` explicitly.
* On the macOS 27 SDK `@State` is a macro whose plugin ships only with Xcode.
  Views use an explicit `State(initialValue:)` stored property instead
  (`@Observable` and `@Environment` work).
