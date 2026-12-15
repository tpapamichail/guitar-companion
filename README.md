# Guitar Companion

A local-first practice app for guitarists on Apple Silicon Macs.
Import a song, separate the original recorded vocals from the band with an
MLX model running on the Mac's GPU, and practice with a synchronized
multitrack mixer. No accounts, no cloud, no telemetry.

The app **extracts** existing recorded parts. It never synthesizes, clones
or imitates any voice.

## Install with Homebrew

On an **Apple Silicon Mac running macOS 15 or later**:

```sh
brew install --cask tpapamichail/tap/guitar-companion
open -a "Guitar Companion"
```

The [Homebrew tap](https://github.com/tpapamichail/homebrew-tap) installs
FFmpeg and the [release app](https://github.com/tpapamichail/guitar-companion/releases/latest)
with Python, MLX and the model converter included. Models download on first use.
Version 0.1.0 is ad-hoc signed and has no Apple notarization. If macOS blocks
the first launch, review [Apple's guidance](https://support.apple.com/en-us/102445)
before deciding whether to open the app.

Use `brew upgrade --cask guitar-companion` to update or
`brew uninstall --cask guitar-companion` to remove the app. Your songs,
takes and models stay in `~/Library/Application Support/GuitarCompanion`.

## Status: Phase 5 (distribution) — all roadmap phases implemented

Working and tested end-to-end on an M4 Pro (24 GB, macOS 27.2):

* Import MP3, WAV, FLAC, M4A, AAC, AIFF (file picker, drag & drop, multiple files),
  with title, artist, album, duration, sample rate and artwork.
* Vocals / instrumental separation on the GPU with
  [mlx-audio-separator](https://github.com/ssmall256/mlx-audio-separator) 0.1.20
  (Mel-Band RoFormer, ZFTurbo vocals v1, pre-converted MLX weights), or at
  *Maximum quality* with BS-RoFormer SW: the instrumental is the sum of its
  five non-vocal stems, so it reuses the 6-stem model (no extra download).
  On a real song where ZFTurbo returned a muffled vocal (active in 45 of
  165 s, −29.5 dB RMS), SW kept it audible in 120 of 165 s at −21.5 dB.
* **6-stem separation** — vocals, drums, bass, guitar, piano, other — with
  BS-RoFormer SW. Its PyTorch checkpoint is downloaded once (~700 MB) and
  converted locally to MLX; separation itself runs on MLX only.
  Both SW modes blend predictions every 3.1 s across roughly 9.3 s windows.
  The extra overlap takes more GPU time. On two 32 s clips, separation took
  about 9 s per clip with the model loaded, up from 4–5 s at the previous stride.
* **4-stem separation** (vocals, drums, bass, other) with HT-Demucs: *Fast*
  (`htdemucs`, 84 MB) or *Maximum quality* (`htdemucs_ft`, bag of 4 models,
  336 MB). Both separate a 60 s clip in ~5.5 s; the fine-tuned bag measured
  0.1–0.6 dB better per stem on our test mix.
* **Steady music during vocals** applies a shared, peak-aware lift of up to
  4 dB to backing parts when their level falls as singing gets louder. Works
  with existing separations. Playback and mix exports use cached copies.
* **Even out vocal volume**: plays an offline-leveled copy of the vocals stem
  (look-ahead gain, +20/−10 dB, gate at −50 dB); on a real song the spread
  between soft and loud phrases fell from 9.7 to 1.9 dB. Playback only.
* Practice presets: Original Mix, Vocals Only, Guitar Practice (everything but
  guitar), Rhythm Section (drums + bass), Guitar Solo. Presets that need stems
  the song does not have are disabled with an explanation; any manual change
  shows "Custom Mix".
* Waveform overview with playhead: click to seek, drag to set an A–B loop.
  Loops are sample-aligned across all stems; save, rename and recall named loops.
* Speed 50–150 % without pitch change and pitch shift ±12 semitones
  (one `AVAudioUnitTimePitch` after the stem submix, so stems cannot drift).
  Speed, pitch and loops are saved per song. Loop boundaries are crossfaded
  (15 ms, equal power) so the wrap does not click.
* **Tempo, beat grid, key and chords**, estimated on the Mac after separation
  (drums drive the tempo; harmony ignores drums and vocals). Every estimate
  shows its uncertainty (≈ tempo, ≈ on uncertain chords, confidence in tooltips) and can
  be corrected: half/double/±1 BPM, tap tempo, "beat 1 here", key picker.
  Chords and key are shown as heard after transposition.
* **Guitar chord guide** with numbered diagrams for all 24 major and minor
  triads in standard tuning. A moving dot cues the next change over the
  final four beats, following speed, loops and count-in.
* Audible and visual metronome with a 1–2 bar count-in. Numbered beats
  follow practice speed, loops and seeks even with the click volume at zero.
* Library sidebar lists artists to filter by.
* Save named mixes per song ("My Mixes"), rename and delete them.
* Export vocals, backing track, the current mix, any single stem or all stems
  to a new folder, as 24-bit WAV, FLAC or 320 kbit/s MP3 (MP3 needs FFmpeg) —
  optionally at the current practice speed and pitch.
* Progress, stage, elapsed time, ETA when measurable, and cancellation.
* Sample-accurate multitrack playback (AVAudioEngine) with per-stem volume,
  mute, solo and pan, master volume, peak limiter, seek.
* Persistent SQLite library: search, sort, favorites, recently practiced,
  remove song / delete generated stems, per-song mixer restored.
* Clipping protection on every export (one static gain, reported).
* **Guitar studio**: guitar input from any audio interface (device, channel,
  buffer size), monitoring with the measured latency shown, chromatic tuner
  with string number and adjustable A4, input level and clipping meter, amp
  chain (gain, bass/mid/treble, drive, delay, reverb) with Clean/Crunch/Lead
  presets, plus any installed Audio Unit effect and its editor.
* **Takes**: record yourself over the song (R). Takes are latency-compensated,
  aligned to the song at any practice speed or transposition, and play back
  in sync with the stems (mute, volume, rename, delete).
* **Practice statistics**: time this week, last 7 days, streak, most practised
  songs — counted only while a song plays, stored locally.
* Optional **import from a web address** through a separately installed
  yt-dlp, only after you confirm you may download the media; no cookies,
  logins or DRM circumvention. Title and artist come from the page, and its
  thumbnail becomes the cover art (centre square, JPEG, at most 1000 px).
* **Self-contained build** (`EMBED_WORKER=1`): relocatable Python runtime in
  the app bundle, app icon, hardened-runtime signing and notarization script.
* English and Greek localization; dark and light mode.

User guide: [English](docs/USER_GUIDE.md) · [Ελληνικά](docs/USER_GUIDE.el.md).
Distribution: [docs/DISTRIBUTION.md](docs/DISTRIBUTION.md).

See [ROADMAP.md](ROADMAP.md) for what comes next and
[ARCHITECTURE.md](ARCHITECTURE.md) for the design.

## Requirements for building from source

* Apple Silicon Mac, macOS 15 or newer.
* Xcode **or** the Command Line Tools (`xcode-select --install`). Swift 6.
* [uv](https://docs.astral.sh/uv/) (`brew install uv`) — manages the worker's
  isolated Python 3.12 environment.
* [FFmpeg](https://ffmpeg.org) (`brew install ffmpeg`) — used by the separator.
* Disk for models, downloaded on first use: ~70 MB for the vocal model,
  ~1.4 GB for the 6-stem model (checkpoint + converted MLX weights),
  ~250 MB / ~1 GB for the fast / max 4-stem models.
  The worker venv is ~940 MB with the converter extra (PyTorch + demucs),
  ~340 MB without.
* Memory: 16 GB works for vocals; 24 GB recommended for 6 stems.

In a development build, Python packages live in `worker/.venv`,
models and the library in `~/Library/Application Support/GuitarCompanion`.

## Build and run

```bash
scripts/setup-worker.sh      # once: creates worker/.venv with MLX + mlx-audio-separator
                             # (+ PyTorch converter; --without-converter skips it and
                             #  hides models that need conversion)
scripts/build-app.sh         # builds build/Guitar Companion.app (arm64, ad-hoc signed)
open "build/Guitar Companion.app"
```

The development build finds the worker through the `GCWorkerPython` key that
`build-app.sh` writes into Info.plist (or the `GC_WORKER_PYTHON`
environment variable). Moving the repository requires rebuilding the app.

For a self-contained app that runs on another Mac, embed the runtime and sign
it (see [docs/DISTRIBUTION.md](docs/DISTRIBUTION.md)):

```bash
EMBED_WORKER=1 scripts/build-app.sh
SIGN_IDENTITY="Developer ID Application: …" NOTARY_PROFILE=gc-notary scripts/sign-and-notarize.sh
```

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
2. Select a goal and press **Separate**. *Play along with the band* selects
   six stems and mutes the guitar. Advanced settings expose mode and quality.
   The first run downloads the model. Later runs work offline. The song menu
   (•••) offers *Separate Again…* and keeps the previous stems until success.
3. Switch mixes above the waveform. Use **Focus Mode** (⇧⌘F) to hide the
   library. Drag a loop and adjust its handles, then save it with the bookmark.
   The large tempo follows playback speed and the smaller number is the original.
4. **Export** the vocals, the backing track or your mix as WAV, FLAC or MP3.
5. **Guitar** (toolbar or ⇧⌘G) opens the guitar window: switch on the input
   (macOS asks for microphone access once), pick the interface and channel,
   tune, shape the sound. Press **R** to record a take over the song; clear an
   A–B loop first. If takes sound early or late on your interface, adjust
   *Latency correction*.

| Shortcut | Action |
|---|---|
| Space | play / pause |
| ⌘. | stop |
| ← / → | back / forward 5 s |
| [ / ] | loop start / end at the playhead |
| `\` | clear loop |
| − / = | slower / faster (5 %) |
| K | metronome on / off |
| T | tap tempo |
| B | beat 1 at the playhead |
| R | record / stop take |
| ⇧⌘G | guitar window |
| ⇧⌘F | toggle Focus Mode |
| ⌘O | import |

## Privacy

All audio stays on this Mac. The only network access is the one-time model
download when a model is first used — the vocal model from Hugging Face
(`mlx-community/mel-roformer-zfturbo-vocals-v1-mlx`, pinned revision), the
6-stem and Demucs checkpoints and configs from the GitHub release assets
used by mlx-audio-separator — plus the separator's model index from GitHub. There is
no analytics or telemetry. Checkpoints are loaded with
`torch.load(weights_only=True)` (no pickled code is executed).

Recording opens the microphone if needed and releases it when the take
ends. If you switched on *Guitar Input* manually, it stays active for
tuning and monitoring until you switch it off. Only recorded takes are
saved to the library folder. Practice statistics stay in the local database.

## Licenses

No license has been selected for Guitar Companion’s own code.

Third-party: mlx-audio-separator (MIT), MLX (MIT), PyTorch (BSD-3, converter
only), demucs (MIT, converter only), CPython (PSF, embedded builds). yt-dlp
(Unlicense) is never bundled; users install it themselves. Model weights: see the respective model cards. The licence of the
BS-RoFormer SW weights is **not yet verified** — check it before any
distribution of the app or of the converted weights. Test fixtures are generated synthetically with
FFmpeg's `lavfi` sources and the macOS `say` voice; no third-party recordings.
