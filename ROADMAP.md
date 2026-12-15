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

Open: quality check on real songs by the user; verify the BS-RoFormer SW
weight licence.

## Phase 3 — Intelligent practice ✅
Tempo/beat grid, key and chord estimates with confidence and manual
correction (verified: Apple Loops test mix detected at 125.0 BPM, true 125);
metronome and count-in; artist filter; shortcuts K, T, B.
Limits: major/minor triads only (no 7ths, sus, slash chords); constant tempo
(no tempo maps); 4/4 assumed for bar accents (beats per bar stored for later).

## Phase 4 — Guitar studio
Audio interface input, low-latency monitoring, recording, tuner, Audio Unit
effects, practice statistics.

## Phase 5 — Distribution
Self-contained worker (relocatable Python runtime inside the bundle),
app icon, Developer ID signing and notarization guide, user documentation.

## Optional
Authorized URL import with yt-dlp as a separately installed, replaceable
component — only for sources where downloading is permitted; no DRM or
access-control circumvention.
