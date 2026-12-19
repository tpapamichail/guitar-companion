<p align="center">
  <img src="Resources/AppIcon-1024.png" width="120" alt="Guitar Companion logo">
</p>

<h1 align="center">Guitar Companion</h1>

<p align="center">
  <strong>Learn the guitar part. Mute it. Play with the band.</strong><br>
  Turn a song into a backing track on your Mac. Your audio stays on your device.
</p>

<p align="center">
  <a href="#install-guitar-companion"><strong>Install</strong></a> ·
  <a href="#your-first-session">First session</a> ·
  <a href="docs/USER_GUIDE.md">User guide</a> ·
  <a href="docs/USER_GUIDE.el.md">Οδηγός στα ελληνικά</a> ·
  <a href="#privacy">Privacy</a> ·
  <a href="LICENSE">MIT License</a>
</p>

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/screenshots/practice-dark.png">
    <img src="docs/screenshots/practice-light.png" width="100%" alt="Focus Mode with the guitar muted, a 12-second loop at 75% speed, and fingering diagrams for the change from C to G">
  </picture>
</p>

## Your first session

1. **Pick a song.** Drop an audio file into the window or press <kbd>⌘O</kbd>. Guitar Companion works on a copy.
2. **Isolate the guitar.** Choose **Play along with the band** and click **Separate**. Once your Mac splits the recording into six tracks, switch between **Guitar only** and **No guitar**.
3. **Work on one change.** Drag across the waveform to loop a few bars. Try 75% speed without changing pitch. In **Focus Mode** (<kbd>⇧⌘F</kbd>), the moving dot cues the next chord.
4. **Record a take.** Clear the loop, plug in your guitar and press <kbd>R</kbd>. Press it again to stop, then listen back with the band.

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/screenshots/mixer-dark.png">
    <img src="docs/screenshots/mixer-light.png" width="49%" alt="Six-channel mixer with the guitar muted and the bass and drums turned up">
  </picture>
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/screenshots/lyrics-dark.png">
    <img src="docs/screenshots/lyrics-light.png" width="49%" alt="Lyrics + Chords highlighting the current line of an original demo with chord changes above the words">
  </picture>
</p>

**Make a backing track.** Adjust the mix or play with just drums and bass. Save your mix with the song or export it as 24-bit WAV, FLAC or 320 kbps MP3 at your chosen speed and pitch.

**Follow the drummer** *(development build).* Press <kbd>K</kbd> to turn on the metronome. When the pulse is clear, the clicks and numbered lights follow tempo changes in the recording. A one- or two-bar count-in uses the tempo where you start playing, including at the start of a loop.

<details>
<summary><strong>Check the meter, accents and tempo</strong></summary>

After separation, the app estimates one time signature for the song and finds the first beat of each bar. Open the meter menu next to BPM to choose **2/4, 3/4, 4/4, 5/4, 6/8, 7/8, 9/8 or 12/8**. An **≈** marks an uncertain estimate. If the pattern is unclear, the app defaults to **≈4/4**.

- **If the strongest click lands on the wrong beat**, move the playhead to the first beat of a bar and press <kbd>B</kbd>. The orange light marks beat one.
- **If the accents feel wrong**, choose a different grouping. In **9/8**, switching from **2+2+2+3** to **2+2+3+2** moves the last accent from 7 to 8. Teal rings mark these softer group accents. Choose **Automatic** to restore the estimated meter.
- **For a steady click**, tap <kbd>T</kbd> in time or adjust the BPM manually. Choose **Follow tempo changes** in the tempo menu to return to the recorded timing when available.

The app saves corrections with each song. It reanalyzes older songs the next time you open them and keeps your corrections.

</details>

**Follow the lyrics** *(in development).* Click a timed line to jump to it. **Lyrics + Chords** places chords above the words and follows transposition. Chord positions are approximate.

<details>
<summary><strong>More practice tools and keyboard shortcuts</strong></summary>

- Import MP3, WAV, FLAC, M4A, AAC or AIFF. Adjust volume and pan, mute or solo each track, and export individual tracks or the whole set.
- Save named loops and mixes for each song. Slow down to 50%, speed up to 150% or transpose by up to 12 semitones in either direction.
- Check the estimated key and chords by ear. For a silent visual pulse, enable the metronome and turn its volume down to zero.
- Paste lyrics, import LRC or TXT, search [LRCLIB](https://lrclib.net/) or use **Transcribe Vocals** to draft timed lyrics on your Mac. Check the words and timing before saving, especially for singing.
- Use the chromatic tuner, try Clean, Crunch or Lead, or load an installed Audio Unit effect. Adjust **Latency correction** if new takes sound early or late.
- Find songs by artist, favorites or recent practice. **Practice Statistics** tracks playing time, streaks and your most-played songs.

| Keys | Action | Keys | Action |
| --- | --- | --- | --- |
| <kbd>Space</kbd> | Play or pause | <kbd>⌘.</kbd> | Stop |
| <kbd>←</kbd> / <kbd>→</kbd> | Seek 5 seconds | <kbd>−</kbd> / <kbd>=</kbd> | Change speed by 5% |
| <kbd>[</kbd> / <kbd>]</kbd> | Set loop start or end | <kbd>&#92;</kbd> | Clear loop |
| <kbd>K</kbd> | Toggle metronome | <kbd>T</kbd> | Tap tempo |
| <kbd>B</kbd> | Set beat one | <kbd>R</kbd> | Start or stop a take |
| <kbd>⇧⌘G</kbd> | Guitar window | <kbd>⇧⌘F</kbd> | Toggle Focus Mode |
| <kbd>⌘O</kbd> | Import files | <kbd>⇧⌘O</kbd> | Import from the web |

</details>

## Install Guitar Companion

You need **Apple Silicon and macOS 15+**. For version 0.1.0, we recommend a local build. You can install it without a paid Apple Developer account.

### Build from source

Install [Homebrew](https://brew.sh/) and Xcode or Apple's Command Line Tools (Swift 6). If needed, run `xcode-select --install` and wait for it to finish. Then run the following in Terminal.

```sh
brew install uv ffmpeg
git clone https://github.com/tpapamichail/guitar-companion.git
cd guitar-companion
git switch --detach v0.1.0
scripts/setup-worker.sh
scripts/build-app.sh
open "build/Guitar Companion.app"
```

For a **development build**, replace `git switch --detach v0.1.0` with `git switch develop`. This includes adaptive beat tracking, automatic meter detection, lyrics and transcription. These features are unavailable in version 0.1.0. The screenshots preview work in progress.

Keep the project folder in place. The app uses the Python environment in `worker/.venv`. If you move the folder, run `scripts/build-app.sh` again from its new location.

### Install with Homebrew

The [Homebrew cask](https://github.com/tpapamichail/homebrew-tap) installs FFmpeg and the [prebuilt app](https://github.com/tpapamichail/guitar-companion/releases/latest) with Python, MLX and the model converter included. **macOS may block version 0.1.0** because it is ad-hoc signed and has no Apple notarization.

```sh
brew install --cask tpapamichail/tap/guitar-companion
open -a "Guitar Companion"
```

<details>
<summary><strong>If macOS blocks the first launch</strong></summary>

On macOS 27.2, Gatekeeper rejected the downloaded app during testing. macOS also stopped the embedded Python worker when tested directly.

Read [Apple's guidance](https://support.apple.com/en-us/102445). Only proceed if you trust the download and are confident it has not been modified.

1. Try opening **Guitar Companion** from **Applications**.
2. In **System Settings → Privacy & Security**, scroll to **Security**.
3. If **Open Anyway** appears for Guitar Companion, click it and confirm with **Open**.

If the option is missing or separation fails to start, quit the app and [build from source](#build-from-source). Launch the local copy with `open "build/Guitar Companion.app"` from the project folder.

</details>

<details>
<summary><strong>Update or remove the cask</strong></summary>

Run `brew upgrade --cask guitar-companion` to update or `brew uninstall --cask guitar-companion` to remove the app. Your songs, takes and models stay in `~/Library/Application Support/GuitarCompanion`.

</details>

### Windows, Linux and macOS: the cross-platform app (preview)

A JUCE port of Guitar Companion runs on **macOS (Apple Silicon), Windows x64 and Linux x64** with the same features and the same library. It lives in [`app/`](app/) and is licensed AGPL-3.0. It has no release yet. Build it from the `feature/juce-port` branch, or download a package from the `juce-release` workflow artifacts. Separation runs on MLX on Apple Silicon and on the CPU elsewhere. **Settings → AI Engine → Install GPU support** adds CUDA on NVIDIA systems. The packages are unsigned:

- **macOS** (`.dmg`, ad-hoc signed): see [If macOS blocks the first launch](#install-with-homebrew).
- **Windows** (`…-windows-x64-setup.exe`): SmartScreen warns about an unknown publisher. Choose **More info → Run anyway**. It installs for the current user without administrator rights.
- **Linux** (`…-linux-x86_64.AppImage`): needs glibc 2.39 or newer (Ubuntu 24.04 or later). Run `chmod +x` on the file, then start it.

Build requirements on every OS: CMake 3.25+, Ninja, [uv](https://docs.astral.sh/uv/), and network access for the first configure. FFmpeg is optional (MP3 export; M4A/AAC import on Windows and Linux).

| OS | Compiler and extra packages |
| --- | --- |
| macOS | Command Line Tools (`xcode-select --install`). Xcode is not needed. |
| Windows | Visual Studio 2022 Build Tools (MSVC). Run the scripts in Git Bash inside an MSVC developer environment (**x64 Native Tools**), with `CC=cl CXX=cl`. Packaging needs Inno Setup 6. |
| Linux | gcc with C++20 support (CI uses Ubuntu 24.04) and the JUCE packages listed in [`.github/workflows/juce.yml`](.github/workflows/juce.yml): ALSA, JACK, curl, freetype, fontconfig and X11 headers. Install `xvfb` and `openbox` for headless tests. |

```sh
scripts/setup-worker.sh                  # worker/.venv (Windows: scripts\setup-worker.ps1)
scripts/test-juce.sh                     # configure, build (debug preset) and run all tests
scripts/build-juce-app.sh                # release package in build/juce/package/
```

The debug app is written to `build/juce/debug/gui/GuitarCompanion_artefacts/Debug/`. Point it at the development worker with `GC_WORKER_PYTHON=$PWD/worker/.venv/bin/python` (Windows: `worker\.venv\Scripts\python.exe`), or configure once with `-DGC_DEV_WORKER_PYTHON=<python>` to write `worker-python.txt` next to the executable. More in [`app/README.md`](app/README.md) and [`app/ARCHITECTURE.md`](app/ARCHITECTURE.md).

## Models and storage

Your Mac downloads each model once, then runs it offline. **16 GB of memory** works for vocals. We recommend **24 GB for six tracks**.

<details>
<summary><strong>Choose a model and check disk space</strong></summary>

| Goal | Model | Approximate disk space |
| --- | --- | --- |
| Vocals and backing track | Mel-Band RoFormer, ZFTurbo vocals v1 (Balanced) | 70 MB |
| Vocals, drums, bass and other | HT-Demucs (Fast or Maximum quality) | 250 MB or 1 GB |
| Vocals, drums, bass, guitar, piano and other | BS-RoFormer SW | 1.4 GB |
| Studio Quality (2, 4 or 6 tracks) | RoFormer ensemble, plus HT-Demucs FT for band modes | 3.2–4.4 GB total, including shared models |
| Timed lyrics from vocals | [Cohere Transcribe 2 Nano](https://huggingface.co/mlx-community/cohere-transcribe-2.0-nano-8bit) (8-bit MLX, development build) | 570 MB |

For vocals at **Maximum quality**, the app reuses the six-track model and sums the five non-vocal tracks. Try it if the Balanced model sounds muffled. To change models, choose **••• → Separate Again…**. The app keeps the previous tracks until the new separation succeeds.

For **Studio Quality**, choose a goal, then open **Advanced settings → Quality**. Studio combines two BS-RoFormer SW passes with Kimberley Jensen's vocals model. Band modes also use fine-tuned HT-Demucs for drums and bass. Six tracks add Becruily's guitar model. Studio takes longer and can leave different artifacts, so compare a familiar section before choosing a setting for practice. The usual quality defaults stay the same.

Studio accepts mono or stereo input and produces stereo 44.1 kHz float WAVs. Allow roughly 1 GB of temporary space for three minutes of six-track audio. The app removes intermediate files after use. The original recording stays untouched.

Studio and the four- and six-track models require a one-time local conversion to MLX. Disk estimates include the checkpoint and converted weights. The development worker uses about 1.1 GB more with the converter installed.

</details>

<details>
<summary><strong>Audio processing and performance measurements</strong></summary>

Separation runs on the Mac GPU with [mlx-audio-separator](https://github.com/ssmall256/mlx-audio-separator) 0.1.20. The following measurements come from an M4 Pro with 24 GB of memory running macOS 27.2. Results depend on the recording.

- **Vocals.** On one 165-second song, ZFTurbo produced 45 seconds of active vocals at −29.5 dB RMS. BS-RoFormer SW produced 120 seconds at −21.5 dB RMS.
- **Six tracks.** Both SW modes blend predictions every 3.1 seconds across roughly 9.3-second windows. With the model loaded, two 32-second clips took about 9 seconds each, up from 4–5 seconds with the previous stride.
- **Four tracks.** HT-Demucs Fast (84 MB checkpoint) and Maximum quality (four models, 336 MB) each took about 5.5 seconds for a 60-second clip. The fine-tuned set improved per-track scores by 0.1–0.6 dB on the test mix.
- **Backing levels.** *Steady music during vocals* lifts backing parts together by up to 4 dB when the music dips during singing. Playback and backing or mix exports use cached copies.
- **Vocal levels.** *Even out vocal volume* uses a playback-only copy with look-ahead gain (+20/−10 dB) and a −50 dB gate. On one song the difference between soft and loud phrases fell from 9.7 to 1.9 dB.
- **Playback.** All tracks share a sample clock and one time and pitch processor. Loops use a 15 ms equal-power crossfade. Exports apply a single gain adjustment when needed to prevent clipping.

</details>

## Privacy

**Audio stays on your Mac.** Guitar Companion extracts recorded parts without cloning or synthesizing voices. There are no accounts, analytics or telemetry. Your library, takes, lyrics, models and practice history live in `~/Library/Application Support/GuitarCompanion`.

- **Model downloads** use Hugging Face for the pinned vocal and transcription models, and GitHub for the model index, checkpoints and configuration files.
- **Search LRCLIB** sends the title and artist you enter. Duration matching happens locally. The app never sends audio to LRCLIB.
- **Web imports** contact the media site through a separately installed copy of [yt-dlp](https://github.com/yt-dlp/yt-dlp). Only download media you have permission to use. The app asks for confirmation and uses no cookies, logins or DRM bypass.
- **Recording** releases the microphone when a take ends. If you enabled **Guitar Input** manually, it stays on for tuning and monitoring until you switch it off.

## Development

[Architecture](ARCHITECTURE.md) · [Worker protocol](docs/WORKER_PROTOCOL.md) · [Distribution](docs/DISTRIBUTION.md) · [Roadmap](ROADMAP.md)

<details>
<summary><strong>Worker setup and distribution builds</strong></summary>

[uv](https://docs.astral.sh/uv/) manages the Python 3.12 environment. [FFmpeg](https://ffmpeg.org/) supports separation and MP3 export. For a smaller build, replace the setup step with `scripts/setup-worker.sh --without-converter`. This omits PyTorch and hides models that need conversion, including the guitar model.

The development app finds the worker through `GCWorkerPython` in Info.plist or the `GC_WORKER_PYTHON` environment variable. Rebuild after moving the repository.

To bundle the worker, run `EMBED_WORKER=1 scripts/build-app.sh`. For a notarized build, follow the [distribution guide](docs/DISTRIBUTION.md) to set up a Developer ID Application certificate and notarization profile.

</details>

### Tests

Run `scripts/test.sh` for the Swift and Python unit tests and the Greek localization check.

To check playback shortcuts, song selection and the sort control in English and Greek, run
`GC_SHORTCUT_TEST=1 scripts/test.sh --filter PlaybackShortcutTests`
in a graphical macOS session. The test brings the app to the foreground
with a temporary library and a silent audio file. It requires no GPU separation.

To measure chord recognition with and without a known beat grid, run
`GC_CHORD_BENCHMARK=1 scripts/test.sh --filter ChordBenchmarkTests`.
This optional benchmark uses the macOS General MIDI sound bank to render
eight chords in all twelve keys on piano and four guitars. It measures the
fraction of 480 seconds labelled correctly, including chord boundaries.
It does not measure accuracy on mixed recordings.

For the cross-platform app, run `scripts/test-juce.sh`. It configures and builds the debug preset and runs the build checks, the Catch2 suite, the Swift compatibility check (macOS) and the Greek localization check. It finishes with the worker's pytest suite. Arguments are Catch2 test specs, for example `scripts/test-juce.sh "[library]"`. Set `SKIP_PYTHON=1` to skip pytest. To run the UI walkthrough and the shortcut self-test on a synthetic song with a stub worker, build the debug preset and run `app/tools/walkthrough/run.sh <out-dir>`. Set `GC_WALKTHROUGH_MODE=band6` for six tracks. Check the PNGs in `<out-dir>/snapshots`.

<details>
<summary><strong>Opt in to real GPU separation tests</strong></summary>

```sh
(cd worker && uv run pytest -m integration)
GC_INTEGRATION=1 GC_WORKER_PYTHON="$PWD/worker/.venv/bin/python" scripts/test.sh --filter EndToEnd
```

Set `GC_TEST_MODEL_DIR` to an existing model folder to reuse cached weights. To run only the Studio GPU test with a synthetic clip, use the following command. An empty cache requires about 2 GB of model downloads plus conversion caches.

```sh
GC_STUDIO_INTEGRATION=1 PYTEST_ADDOPTS="-m integration -k studio_six_stem_reconstruction_on_gpu" scripts/test.sh --filter ModelSelectionTests
```

</details>

## Licenses

Guitar Companion is available under the [MIT License](LICENSE). You can use, modify and distribute the software, including commercially. Keep the copyright and permission notices in all copies or substantial portions of the software.

Third-party software and model weights retain their own licenses. **Redistribution rights for the BS-RoFormer SW, Kimberley Jensen vocals and Becruily guitar weights remain unverified.** Check the licenses before redistributing any of these weights. Studio downloads [Kimberley Jensen vocals](https://github.com/nomadkaraoke/python-audio-separator/releases/tag/model-configs) and [Becruily guitar](https://huggingface.co/becruily/mel-band-roformer-guitar) on demand. See the respective model cards for other weights.

<details>
<summary><strong>Third-party software and test material</strong></summary>

| Software | License | Use |
| --- | --- | --- |
| mlx-audio-separator, mlx-audio, MLX | MIT | Local audio processing |
| PyTorch | BSD-3-Clause | Model conversion |
| demucs | MIT | Model conversion |
| CPython | PSF | Embedded builds |
| yt-dlp | Unlicense | Optional web imports, installed separately |

Test fixtures use FFmpeg's `lavfi` sources and the macOS `say` voice. The screenshots use synthetic audio and original lyrics created for this README.

</details>
