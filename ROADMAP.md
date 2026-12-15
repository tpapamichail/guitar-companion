# Roadmap

## Phase 0 — Discovery ✅
Environment verified (macOS 27.2, M4 Pro, 24 GB, Swift 6.4 CLT, Python 3.12 via
uv, FFmpeg 9.1, MLX 0.32.5, mlx-audio-separator 0.1.20). Architecture and
protocol documented.

## Phase 1 — MVP ✅ (this milestone)
Import, vocals/instrumental separation on the GPU, synchronized multitrack
playback, volume/mute/solo/pan, SQLite library, export WAV/FLAC, progress
and cancellation, en/el.

## Phase 2 — Music practice (next)
1. **4- and 6-stem separation.** Candidates verified in the separator catalog:
   `htdemucs_ft` (vocals/drums/bass/other) and `BS-Roformer-SW`
   (vocals/drums/bass/guitar/piano/other). Both need first-run conversion from
   PyTorch checkpoints (`mlx-audio-separator[convert]`) — add as an optional,
   isolated conversion step, then cache safetensors. Measure time and memory.
2. Practice presets: Guitar Practice, Rhythm Section, Guitar Solo (disabled
   with an explanation when the stems are missing), custom saved mixes.
3. Waveform overview with playhead (Accelerate peak decimation, cached per song).
4. A–B loop, saved named loops.
5. Speed 50–150 % without pitch change and pitch shift in semitones
   (`AVAudioUnitTimePitch` after the submix).
6. Quality presets mapped to real models (fast / balanced / max).

## Phase 3 — Intelligent practice
BPM, key and chord estimates with confidence and manual correction;
metronome and count-in; library improvements; more keyboard shortcuts.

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
