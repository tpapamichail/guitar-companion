# Guitar Companion — User Guide

Guitar Companion lets you practise along with the original recording of a
song: it separates the recorded vocals, drums, bass, guitar and other parts
on your Mac, and you choose what to hear. Nothing is uploaded; no voices are
generated or imitated.

Requirements: a Mac with Apple Silicon (M1 or newer), macOS 15 or later,
16 GB of memory recommended for 6-stem separation.

## 1. Add songs

* **File → Import Audio…** (⌘O) or drag files onto the window. MP3, WAV,
  FLAC, M4A, AAC and AIFF are supported. Your original file is copied into
  the library and never changed.
* Optional: **File → Import from Web Address…** (⇧⌘O) for media you own or
  are allowed to download. It needs yt-dlp and FFmpeg (`brew install yt-dlp ffmpeg`) and your
  confirmation; nothing behind a login, paywall or copy protection is
  downloaded. The page's title, artist and thumbnail (cropped to a square
  around its centre) fill in the song's details; edit them with the pencil.

## 2. Separate

Select a song and choose what to separate:

| Mode | Parts | Model |
|---|---|---|
| Vocals / Instrumental | 2 | Balanced: Mel-Band RoFormer (fast, 68 MB). Maximum quality: BS-RoFormer SW (same model as 6 stems; use it when the vocal sounds muffled or too quiet) |
| 4 stems | vocals, drums, bass, other | HT-Demucs (Fast or Maximum quality) |
| 6 stems | vocals, drums, bass, guitar, piano, other | BS-RoFormer SW |

The highest quality on offer is preselected; choose *Balanced* or *Fast* for a quicker, smaller model.

The first use of a model downloads it (and for 4/6 stems converts it once);
later separations work offline. A 3-minute song takes roughly 10–25 seconds
on an M4. *Separate Again…* tries another mode and keeps your current stems
until the new ones are ready.

## 3. Practise

* **Mixer**: volume, mute (M), solo (S) and pan per part. Presets such as
  *Guitar Practice* (everything except guitar) set it up in one click; save
  your own mixes under *My Mixes*.
* **Even out vocal volume** (in the mixer, when the song has a vocals part):
  a solo voice naturally swings between soft and loud phrases. This switch
  plays a leveled copy instead: quiet phrases are raised (up to +20 dB),
  loud ones held back, pauses and breaths left alone. The copy is made once
  (a few seconds), the original part is not changed, and exports use the
  original.
* **Speed** 50–150 % without changing pitch; **Transpose** ±12 semitones.
* **Loops**: drag over the waveform, or press [ and ] at the playhead. Save
  loops you return to.
* **Tempo, key and chords** are estimated after separation. They are
  estimates: faint chords and "≈" mean low confidence. Correct the tempo
  (½×, 2×, ±1, Tap) and the key; set beat 1 with B.
* **Metronome** (K) and a one- or two-bar **count-in** follow the song's beat,
  speed and loops.

## 4. Guitar

Click **Guitar** in the toolbar (⇧⌘G).

1. Connect your audio interface and turn on **Guitar Input**. macOS asks
   once for microphone access — this is how every app receives audio input.
2. Pick the **Device** and the **Channel** your guitar is plugged into. A
   smaller **Buffer** lowers the monitoring delay (shown in ms); raise it if
   you hear crackles. For the lowest delay, also choose your interface as the
   system sound output.
3. **Tuner**: play one string; the note, string number and cents appear.
   Change the reference (A4 = 440 Hz) if your band tunes differently.
4. **Amp & Effects**: start from Clean, Crunch or Lead and adjust gain, tone,
   drive, delay and reverb. **Audio Unit** adds any installed effect plug-in;
   *Show Effect Interface* opens its own controls. Turn off *Monitor Guitar*
   if your interface already lets you hear yourself directly.

## 5. Record takes

Press **R** (or the record button) while a song is open. Playback starts
with the count-in if one is set; press R again to stop. Takes are placed in
time with the song — at any speed or transposition — and play back with the
stems. Mute, adjust or rename them under *Takes*. Clear an A–B loop before
recording.

If takes sound slightly early or late with your interface, change *Latency
correction* in the Guitar window (positive moves future takes earlier).

## 6. Export

**Export** saves the vocals, the backing track, the current mix, a single
stem or all stems as WAV, FLAC or MP3 (MP3 needs FFmpeg:
`brew install ffmpeg`), optionally at your practice speed and pitch. Exports
are protected from clipping.

## 7. Statistics

**Practice Statistics** in the sidebar shows your time this week, the last
seven days, your streak and your most-practised songs. Only time while a
song is playing counts. It is stored on this Mac.

## Shortcuts

| Key | Action | Key | Action |
|---|---|---|---|
| Space | play / pause | K | metronome |
| ⌘. | stop | T | tap tempo |
| ← / → | 5 s back / forward | B | beat 1 here |
| [ / ] | loop start / end | R | record take |
| \ | clear loop | ⇧⌘G | guitar window |
| − / = | slower / faster | ⌘O / ⇧⌘O | import file / web address |

## Privacy

All audio processing happens on your Mac. The app downloads only model
weights, when a model is first used. There are no accounts, analytics or
telemetry. Your library lives in `~/Library/Application Support/GuitarCompanion`.
