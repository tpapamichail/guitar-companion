# Roadmap

## Phase 0 — Discovery ✅
Environment verified (macOS 27.2, M4 Pro, 24 GB, Swift 6.4 CLT, Python 3.12 via
uv, FFmpeg 9.1, MLX 0.32.5, mlx-audio-separator 0.1.20). Architecture and
protocol documented.

## Phase 1 — MVP ✅
Import, vocals/instrumental separation on the GPU, synchronized multitrack
playback, volume/mute/solo/pan, SQLite library, export WAV/FLAC, progress
and cancellation, en/el.

## Phase 2 — Music practice ✅ (this milestone)
Done:
* 6-stem separation with BS-RoFormer SW (one-time local conversion; 3-min song
  ≈ 23 s, peak ≈ 7.3 GB). Download progress; partial downloads cleaned up.
* Practice presets with disabled state and explanation; Custom Mix.
* Waveform overview (cached), A–B loop by drag or `[` `]`, saved named loops.
* Speed 50–150 % without pitch change, pitch shift ±12 semitones; per song.

* 4 stems: HT-Demucs (fast) and HT-Demucs fine-tuned (max), measured.
  `htdemucs_6s` was evaluated and rejected (guitar 3.1 dB, piano 0.3 dB SDR).
* Loop-boundary crossfade; named mixes; MP3, single-stem, all-stems export and
  export at practice speed/pitch.
* Vocals/instrumental at maximum quality with BS-RoFormer SW (non-vocal stems
  summed into the instrumental), added after ZFTurbo muffled a real song's vocal.

Open: quality check on real songs by the user; verify the BS-RoFormer SW
weight licence.

## Phase 3 — Intelligent practice ✅
Tempo/beat grid, key and chord estimates with confidence and manual
correction (verified: Apple Loops test mix detected at 125.0 BPM, true 125);
adaptive beat tracking, metronome and local-tempo count-in, artist filter
and shortcuts K, T, B. Automatic meter and downbeat detection supports
eight time signatures with manual grouping and downbeat correction.
The app uses one meter per song. Chord recognition and guitar diagrams
cover major, minor, 7, maj7, m7, sus2, sus4 and slash bass notes.

## Phase 4 — Guitar studio ✅
Done: input device and channel selection, buffer size, monitoring with
measured latency, tuner (YIN, ±1 cent on synthetic strings, A4 430–450 Hz),
input meter with clipping, amp chain (gain/EQ, drive, delay, reverb) with
Clean/Crunch/Lead presets, any installed Audio Unit effect with its own
editor, takes recorded in time with the song (latency-compensated, any speed
and transposition; mute, volume, rename, delete), practice statistics
(week, last 7 days, streak, most practised songs).

Verified offline (unit tests) and in the app with a synthetic capture: a
burst recorded at 75 % speed and −2 semitones landed 3 ms from its expected
song position.
Not yet verified with a real audio interface: monitoring latency in practice,
channel routing on multi-input interfaces, the automatic latency figure
(adjust with *Latency correction*), third-party AU editors.
Limits: one rig input (mono); the rig follows the input device's output
(macOS shares one device unit per engine) — choose the interface as the
system output for lowest latency; no recording while looping.

## Phase 5 — Distribution ✅
Done: self-contained worker (`EMBED_WORKER=1`, relocatable CPython 3.12 with
hash-checked locked dependencies; verified after moving it and with an empty
environment), app icon (`scripts/make-icon.swift`), hardened-runtime signing
and notarization script plus guide (docs/DISTRIBUTION.md), entitlements, user
guide in English and Greek. Verified: the ad-hoc signed hardened-runtime app
separates 6 stems with the embedded runtime.
Open: a real Developer ID signing and notarization run (no certificate was
available); the PyTorch converter under a Developer ID hardened runtime.

## Optional — web import ✅
Import from a web address with a separately installed yt-dlp, behind an
explicit permission confirmation; argument array only, user config ignored,
no cookies or credentials (so nothing behind a login, paywall or DRM).
Tested with a stand-in executable; not run against real sites.

## Phase 6 — Cross-platform JUCE port ✅ (hardware checks open)
Done (`app/`, AGPL-3.0; plan and parity audit in docs/JUCE_PORT_PLAN.md):
a JUCE 8 C++20 app for macOS arm64, Windows x64 and Linux x64 with the
features of Phases 1–5, the web import, lyrics and transcription. It reads
and writes the Swift app's library (same SQLite schema, song documents and
files, checked both ways with the real Swift types). The worker has a PyTorch
backend (python-audio-separator) next to MLX, with CPU on every OS and CUDA as
an in-app "Install GPU support" download. Plug-ins: VST3 on all OSes, AU on
macOS, LV2 on Linux, scanned out of process. Unsigned packages with the
embedded worker: dmg, Inno Setup installer, AppImage. CI builds and tests on
all three OSes and runs the UI walkthrough on macOS and Linux.

Differences: Studio Quality six tracks and the ZFTurbo vocals model are
MLX-only; transcription uses Whisper small on PyTorch (weaker in Greek);
built-in amp effects and time-stretching sound different from Apple's units;
plug-ins run in process; the Windows installer wizard is English only; the
custom-drawn views (lyrics rows, chord guide, meters, statistics) are not yet
exposed to screen readers.

Needs real hardware or systems (not verifiable in CI):
* monitoring and recording latency with real audio interfaces (CoreAudio,
  WASAPI/ASIO, ALSA/JACK/PipeWire), channel routing on multi-input interfaces
  and the latency-correction default;
* separate input and output devices: clock drift over long takes (no drift
  compensation; one interface recommended);
* Install GPU support and CUDA separation on NVIDIA GPUs (Windows, Linux);
  CPU separation times on typical laptops;
* third-party VST3/AU/LV2 plug-ins and their editors; HiDPI on Windows/Linux;
* Linux distributions: the AppImage needs glibc ≥ 2.39 (Ubuntu 24.04 or later);
* MLX separation through the JUCE app's embedded worker on Apple Silicon;
* a Swift ↔ JUCE round trip on a copy of a real, long-used library.
