# Guitar Companion

A private, local-first practice app for guitarists on Apple Silicon Macs.
Import a song, separate the original recorded vocals from the band with an
MLX model running on the Mac's GPU, and practice with a synchronized
multitrack mixer. No accounts, no cloud, no telemetry.

The app **extracts** existing recorded parts. It never synthesizes, clones
or imitates any voice.

## Status: Phase 1 MVP

Working and tested end-to-end on an M4 Pro (24 GB, macOS 27.2):

* Import MP3, WAV, FLAC, M4A, AAC, AIFF (file picker, drag & drop, multiple files),
  with title, artist, album, duration, sample rate and artwork.
* Vocals / instrumental separation on the GPU with
  [mlx-audio-separator](https://github.com/ssmall256/mlx-audio-separator) 0.1.20
  (Mel-Band RoFormer, ZFTurbo vocals v1, pre-converted MLX weights).
* Progress, stage, elapsed time, ETA when measurable, and cancellation.
* Sample-accurate multitrack playback (AVAudioEngine) with per-stem volume,
  mute, solo and pan, master volume, peak limiter, seek.
* Persistent SQLite library: search, sort, favorites, recently practiced,
  remove song / delete generated stems, per-song mixer restored.
* Export vocals only, backing track (no vocals) or the current mix to 24-bit
  WAV or FLAC, with clipping protection.
* English and Greek localization; dark and light mode.

See [ROADMAP.md](ROADMAP.md) for what comes next and
[ARCHITECTURE.md](ARCHITECTURE.md) for the design.

## Requirements

* Apple Silicon Mac, macOS 15 or newer.
* Xcode **or** the Command Line Tools (`xcode-select --install`). Swift 6.
* [uv](https://docs.astral.sh/uv/) (`brew install uv`) — manages the worker's
  isolated Python 3.12 environment.
* [FFmpeg](https://ffmpeg.org) (`brew install ffmpeg`) — used by the separator.
* About 70 MB of disk for the vocal model, downloaded on first separation.

Nothing is installed system-wide: Python packages live in `worker/.venv`,
models and the library in `~/Library/Application Support/GuitarCompanion`.

## Build and run

```bash
scripts/setup-worker.sh      # once: creates worker/.venv with MLX + mlx-audio-separator
scripts/build-app.sh         # builds build/Guitar Companion.app (arm64, ad-hoc signed)
open "build/Guitar Companion.app"
```

The app finds the worker through the `GCWorkerPython` key that
`build-app.sh` writes into Info.plist (or the `GC_WORKER_PYTHON`
environment variable). Moving the repository requires rebuilding the app.

## Tests

```bash
scripts/test.sh                                    # Swift + Python unit tests
# real GPU separation (Python worker + Swift end-to-end):
(cd worker && uv run pytest -m integration)
GC_INTEGRATION=1 GC_WORKER_PYTHON=$PWD/worker/.venv/bin/python scripts/test.sh --filter EndToEnd
```

Set `GC_TEST_MODEL_DIR` to a folder that already holds the model to avoid
re-downloading it in integration tests.

## Using the app

1. **Import Audio…** (⌘O) or drop files onto the window. Your original file
   is copied into the library and never modified.
2. Select the song, choose *Vocals / Instrumental*, press **Separate**.
   The first run downloads the model (about 68 MB), later runs are offline.
3. Use the mixer: mute the instrumental to hear the singer alone, or use the
   presets. Space plays/pauses, ← / → skip 5 seconds, ⌘. stops.
4. **Export** the vocals, the backing track or your mix as WAV or FLAC.

## Privacy

All audio stays on this Mac. The only network access is the model download
from Hugging Face (`mlx-community/mel-roformer-zfturbo-vocals-v1-mlx`,
pinned revision) when you first separate, and the separator's model index
from GitHub. There is no analytics or telemetry.

## Licenses

Guitar Companion's own code: not yet licensed (private project).
Third-party: mlx-audio-separator (MIT), MLX (MIT), model weights see the
model card on Hugging Face. Test fixtures are generated synthetically with
FFmpeg's `lavfi` sources and the macOS `say` voice; no third-party recordings.
