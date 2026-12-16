# Guitar Companion — User Guide

Guitar Companion lets you practise along with the original recording of a
song: it separates the recorded vocals, drums, bass, guitar and other parts
on your Mac, and you choose what to hear. Your audio stays on your Mac. The app
never generates or imitates voices.

Requirements: a Mac with Apple Silicon (M1 or newer), macOS 15 or later,
16 GB of memory recommended for 6-stem separation.

### App language

Open **Guitar Companion → Settings** (⌘,) and choose **App language**.
Select **English**, **Ελληνικά** or **Automatic (system language)** to follow
the macOS language for Guitar Companion. The setting is saved on this Mac.
It does not change the language used to transcribe vocals.

In Greek, the chord guide shows a smaller Greek reading below the current
and next symbols. **Lyrics + Chords** shows it beside the current chord.
For example, Am has the reading λα μινόρε and C/E has ντο/μι. Both forms
follow transposition. The waveform and chords above words keep the compact
letter symbols.

### Appearance

In **Guitar Companion → Settings** (⌘,), choose **Light** or **Dark** under
**Appearance**. All app windows update immediately and the app remembers
your choice on this Mac. Choose **System** (the default) to follow macOS,
including automatic changes between light and dark.

## 1. Add songs

* **File → Import Audio…** (⌘O) or drag files onto the window. MP3, WAV,
  FLAC, M4A, AAC and AIFF are supported. Your original file is copied into
  the library and never changed.
* Optional: **File → Import from Web Address…** (⇧⌘O) for media you own or
  are allowed to download. It needs yt-dlp and FFmpeg (`brew install yt-dlp ffmpeg`) and your
  confirmation; nothing behind a login, paywall or copy protection is
  downloaded. The page's title, artist and thumbnail (cropped to a square
  around its centre) fill in the song's details; edit them in the song menu (•••).

## 2. Separate

Select a song, choose a goal, then press **Separate**. The app saves the
initial mix with the song, even if you switch to another song while it works.

| Goal | Separation | What you hear |
|---|---|---|
| Play along with the band | 6 stems | Everything except guitar |
| Study the guitar part | 6 stems | Guitar only |
| Remove vocals | Vocals / Instrumental | Instrumental |
| Play with drums and bass | 4 stems | Rhythm section |

**Advanced settings** lets you choose the mode and quality directly. Changing
to a different mode clears the goal and starts with the full mix.

| Mode | Parts | Model |
|---|---|---|
| Vocals / Instrumental | 2 | Balanced: Mel-Band RoFormer (fast, 68 MB). Maximum quality: BS-RoFormer SW (same model as 6 stems; use it when the vocal sounds muffled or too quiet) |
| 4 stems | vocals, drums, bass, other | HT-Demucs (Fast or Maximum quality) |
| 6 stems | vocals, drums, bass, guitar, piano, other | BS-RoFormer SW |

**Studio Quality** is optional for all three modes. Choose your goal first, then select **Advanced settings → Quality → Studio Quality**. Studio uses several passes to isolate vocals and, in band modes, individual instruments. Select six stems for the dedicated guitar model. The first run downloads missing models and converts them on your Mac. Each goal still starts with its usual quality setting.

The first use of a model downloads it (and for 4/6 stems converts it once);
later separations work offline. The standard modes take roughly 10–25 seconds for a 3-minute song
on an M4. Allow extra time for Studio. Use **••• → Separate Again…** to try another mode. Cancelling
restores the previous mix, position and loop if the song is still selected.

## 3. Practise

* **Focus Mode** (⇧⌘F) hides the library and enlarges the chord display.
  Press the shortcut again or choose **Show Library** to return.
* The buttons above the waveform switch mixes. The **Mixer** and **Takes**
  headings expand or collapse their controls. Meters show stem levels after
  the channel fader, before master gain.

* **Mixer**: volume, mute (M), solo (S) and pan per part. Presets such as
  *Guitar Practice* (everything except guitar) set it up in one click; save
  your own mixes under *My Mixes*.
* **Steady music during vocals** helps when the backing gets quieter as
  the singer comes in. It starts on for new *Remove vocals* jobs. For an
  existing song, choose *Without Vocals* and try the switch in the mixer.
  No new separation is needed. It looks for repeated dips and nearby music
  with little singing. It can leave the audio unchanged when that evidence
  is missing. Switch it off if a dip is part of the arrangement.
  The first use caches a copy of each affected backing part next to the
  stems. Both *Current Mix* and *Backing Track* exports follow the switch.
  Individual stem exports always use the original parts.
* **Even out vocal volume** (in the mixer, when the song has a vocals part):
  a solo voice naturally swings between soft and loud phrases. This switch
  plays a leveled copy instead: quiet phrases are raised (up to +20 dB),
  loud ones held back, pauses and breaths left alone. The copy is made once
  (a few seconds), the original part is not changed, and exports use the
  original.
* **Speed** 50–150 % without changing pitch; **Transpose** ±12 semitones.
* **Loops**: drag over the waveform, or press [ and ] at the playhead. Drag either
  handle to refine the loop. The bookmark saves it and the repeat button
  opens saved loops.
* **Tempo, key and chords** are estimated after separation.
  The ≈ symbol marks low confidence. When a pulse is clear, the clicks,
  lights and waveform follow individual beats. The BPM display averages up
  to four local intervals and accounts for playback speed. A count-in uses
  the tempo at the playback or loop start. Weak rhythmic evidence gives a
  steady click instead.
* **Tempo corrections** — press B on beat one to move the clicks together
  while keeping the timing changes. Manual tempo edits (½×, 2×, ±1, Tap)
  select a fixed BPM. Choose **Follow tempo changes** in the tempo menu to
  restore tracked timing without resetting the key or beat-one correction.
  The option appears when the song has a detected beat map. Older songs are
  analysed again on first load, keeping manual corrections.
* **Time signature** — the menu next to BPM shows the estimated meter and
  grouping for the song. Choose 2/4, 3/4, 4/4, 5/4, 6/8, 7/8, 9/8 or 12/8
  and a grouping by ear, or select **Automatic** to follow the estimate.
  The app stores your choice with the song. Press B on the first beat of
  a bar to correct the downbeat independently. An ≈ marks an uncertain
  estimate. When there is no clear pattern, the app uses ≈4/4. The meter
  stays the same throughout the song, even as the tempo changes.
* **Chord guide** shows the current and upcoming shapes in standard tuning.
  Read strings from low E on the left to high E on the right. Skip strings
  marked × and play open strings marked ○. Numbers 1–4 mean index through
  little finger. A horizontal bar means a barre, and a number to the left
  gives the starting fret. Transposing changes both diagrams.
* **Chord symbols** include major and minor, dominant 7th (G7), major 7th
  (Cmaj7), minor 7th (Am7), sus2 and sus4. The note after a slash is the
  bass note. For example, C/E means a C chord with E as the lowest note.
  Transposing up two semitones changes it to D/F#. If a separate bass note
  brings a seventh chord to five distinct notes, the diagram omits the fifth.
  Check the bass by ear when two names share the same notes, as Dsus2 and
  Asus4 do.
* **When to change** — prepare the shape on the right. The dot moves toward
  the ring over the final four beats. Play as it reaches the ring and the
  new chord lights up on the left. The time above the line accounts for
  playback speed. A dash means no clear chord. The timing follows the
  estimated chord changes, including across A–B repeats and the count-in.
* **Metronome** (K) and a one- or two-bar **count-in** follow the song's beat,
  speed and loops. The numbered lights mark the first beat of each bar in
  orange. Teal rings and a softer accent mark the other group starts.
  For example, 9/8 grouped as 2+2+2+3 accents positions 1, 3, 5 and 7.
  When a pulse spans several clicks, the meter menu shows the number of
  clicks per pulse. For a silent pulse, turn the metronome volume down to zero.

### Lyrics and chords

After separation, choose **Lyrics** or **Lyrics + Chords** above the waveform.
Open **Add Lyrics…** to paste text, import a UTF-8 LRC or TXT file up to 1 MB,
or search LRCLIB. Check the title and artist before searching. Editing the
search fields leaves your library metadata unchanged. Select a result to
preview its text, then click **Save**. The pencil opens the editor again.
Clear the text and click **Remove Lyrics** to remove the saved copy.

When LRCLIB has no matching recording, choose **Transcribe Vocals** in the
empty lyrics editor. You can also use it without searching first. Leave
**Detect language** selected or choose the language of the song, such as
Greek. The first use downloads about 570 MB. The Mac processes the isolated
vocals locally with Cohere Transcribe 2 Nano. Review the draft, correct any
misheard lyrics or line breaks and click **Save**. **Cancel** leaves saved
lyrics unchanged. The model is trained for speech and can miss or repeat
words in music. **Stop** discards the result immediately. The worker may
still be finishing a download or inference before it accepts another job.

* For synced playback, start each line with a timestamp such as
  `[01:23.45]`. A timestamp with no text marks an instrumental break.
  Without timestamps on every lyric line, the sheet displays as plain text.
* Click a timed line to seek. Jumping outside an active loop clears it.
  Turn off **Auto-scroll** to read ahead while the current line stays highlighted.
* **Lyrics + Chords** shows the current chord even with plain text.
  With timed lyrics it also places chord changes above the words, assuming
  even spacing within each line. These positions are approximate. The chords
  follow **Transpose**, and ≈ marks a low-confidence chord.

## 4. Guitar

Click **Guitar** in the toolbar (⇧⌘G).

1. Connect your audio interface and turn on **Guitar Input**. macOS asks
   once for microphone access — this is how every app receives audio input.
2. Expand **Device and buffer** and pick the **Device** and the **Channel** your guitar is plugged into. A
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
with the count-in if one is set. Press **R** again or **Stop** to finish.
The app releases the microphone when the take ends. If you turned on
**Guitar Input** yourself, it stays on for tuning and monitoring. Click
**Input on** in the playback bar to turn it off.

Takes stay in time with the song at any speed or transposition and play
back with the stems. Mute, adjust or rename them under *Takes*. Clear an
A–B loop before recording.

If takes sound slightly early or late with your interface, change *Latency
correction* in the Guitar window (positive moves future takes earlier).

Before removing a song with takes, choose **Save Takes and Remove…** to
copy all its aligned WAV files into a new folder outside the managed songs.
Cancelling the folder picker or a failed copy keeps the song. **Delete Song
and Takes** permanently removes the library copy and all its recordings.
The original audio file stays untouched.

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

Audio processing happens on your Mac. Model downloads and web imports need
network access. **Search LRCLIB** sends the title and artist to LRCLIB only
when you click it. Saved lyrics work offline. There are no accounts, analytics
or telemetry. Your library lives in `~/Library/Application Support/GuitarCompanion`.
