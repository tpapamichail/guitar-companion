// Port of the audio suites of MetronomeTests.swift: `ClickTrackTests` and the
// player-level `MetronomePlaybackTests`. The pure grid / MetronomeBeat tests (and
// the pure assertions of the player tests) are in tests/analysis/MetronomeModelTests.cpp
// (WP6b). New: the click file is exactly as long as asked and its clicks at a
// chunk boundary are complete, a count-in with a tempo of 0 is skipped, a pause
// during the count-in resumes with a full count-in, and the click lane follows
// a loop.
#include <catch2/catch_test_macros.hpp>

#include "gc/analysis/CountIn.h"
#include "gc/analysis/SongAnalysis.h"
#include "gc/audio/ClickTrack.h"
#include "gc/audio/PlaybackEngine.h"
#include "support/AudioTestSupport.h"

#include <cmath>
#include <vector>

using gc::Chord;
using gc::ChordSegment;
using gc::CountIn;
using gc::LoopRegion;
using gc::Meter;
using gc::MeterEstimate;
using gc::SongAnalysis;
using gc::StemKind;
using gc::audio::ClickTrack;
using gc::audio::PlaybackEngine;
using gc::test::TempDirectory;
using gc::test::writeTone;

namespace
{
constexpr double sr = 44100.0;
constexpr double twoPi = 2.0 * juce::MathConstants<double>::pi;

/** Times (s) where the signal's 5 ms RMS first rises above `threshold` after silence. */
std::vector<double> onsets (const juce::AudioBuffer<float>& b, double sampleRate = sr, float threshold = 0.05f)
{
    const auto* x = b.getReadPointer (0);
    const auto win = static_cast<int> (0.005 * sampleRate);
    std::vector<double> result;
    bool active = false;
    for (int i = 0; i + win < b.getNumSamples(); i += win)
    {
        float sum = 0;
        for (int j = i; j < i + win; ++j)
            sum += x[j] * x[j];
        const auto loud = std::sqrt (sum / static_cast<float> (win)) > threshold;
        if (loud && ! active)
            result.push_back (i / sampleRate);
        active = loud;
    }
    return result;
}

double levelDB (const juce::AudioBuffer<float>& b, double from, double to)
{
    const auto a = static_cast<int> (from * sr), e = static_cast<int> (to * sr);
    double sum = 0;
    for (int i = a; i < e; ++i)
        sum += static_cast<double> (b.getSample (0, i)) * b.getSample (0, i);
    return 10 * std::log10 (sum / (e - a) + 1e-20);
}

std::vector<double> stride (double from, double to, double by)
{
    std::vector<double> values;
    for (auto v = from; v < to - 1e-12; v += by)
        values.push_back (v);
    return values;
}

/** Swift `player(_:stemTone:)`: a 4 s guitar stem and a click track every 0.5 s from 0.25 s. */
void loadPlayer (PlaybackEngine& p, const TempDirectory& dir, bool stemTone)
{
    const auto stem = dir / "guitar.wav";
    writeTone (stem, 4, sr, 2,
               [stemTone] (juce::int64 i, double rate)
               { return stemTone ? 0.3f * static_cast<float> (std::sin (twoPi * 220 * static_cast<double> (i) / rate)) : 0.0f; });
    const auto click = dir / "click.wav";
    ClickTrack::write (click, stride (0.25, 4, 0.5), { 0 }, {}, 4 * 44100, sr);
    p.load ({ { StemKind::guitar, stem } });
    p.setClickTrack (click);
}

SongAnalysis grid()
{
    SongAnalysis a;
    a.stemsFolder = "job";
    a.detectedBPM = 120;
    a.bpmConfidence = 1;
    a.detectedFirstBeat = 0.25;
    return a;
}

SongAnalysis chords (std::vector<ChordSegment> segments)
{
    SongAnalysis a;
    a.stemsFolder = "job";
    a.detectedBPM = 120;
    a.bpmConfidence = 1;
    a.detectedFirstBeat = 0;
    a.chords = std::move (segments);
    return a;
}

/** Strength of `hz` in the 882 samples from `start` (single-bin DFT). */
double strength (const juce::AudioBuffer<float>& b, double hz, int start)
{
    double real = 0, imaginary = 0;
    for (int i = 0; i < 882; ++i)
    {
        const auto angle = i * twoPi * hz / sr;
        real += b.getSample (0, start + i) * std::cos (angle);
        imaginary += b.getSample (0, start + i) * std::sin (angle);
    }
    return std::hypot (real, imaginary);
}
} // namespace

// MARK: - ClickTrackTests

TEST_CASE ("ClickTrack: writes clicks on the beat grid", "[audio][metronome]")
{
    TempDirectory dir;
    const auto file = dir / "click.wav";
    ClickTrack::write (file, { 0.25, 0.75, 1.25 }, { 0 }, {}, 88200, sr);
    const auto audio = gc::test::readAll (file);
    CHECK (audio.buffer.getNumSamples() == 88200);
    CHECK (audio.buffer.getNumChannels() == 2);
    CHECK (audio.sampleRate == sr);
    CHECK (audio.usesFloatingPointData);
    const auto found = onsets (audio.buffer);
    REQUIRE (found.size() == 3);
    const std::vector<double> expected { 0.25, 0.75, 1.25 };
    for (size_t i = 0; i < found.size(); ++i)
        CHECK (std::abs (found[i] - expected[i]) < 0.006);
}

TEST_CASE ("ClickTrack: rendered group accents are between downbeats and ordinary clicks", "[audio][metronome]")
{
    TempDirectory dir;
    const auto file = dir / "groups.wav";
    ClickTrack::write (file, { 0, 0.25, 0.5 }, { 0 }, { 2 }, 44100, sr);
    const auto audio = gc::test::readAll (file).buffer;
    const auto first = levelDB (audio, 0, 0.02);
    const auto plain = levelDB (audio, 0.25, 0.27);
    const auto group = levelDB (audio, 0.5, 0.52);
    CHECK (first > group);
    CHECK (group > plain);
}

TEST_CASE ("ClickTrack: the buffer matches the Swift click formula sample for sample", "[audio][metronome]")
{
    // Accent: 1.6 kHz, amplitude 0.6, 25 ms, decaying with exp(-160 t), at the rounded onset sample.
    const auto b = ClickTrack::buffer ({ 0.5 / sr * 3 }, { 0 }, {}, 2000, sr); // onset 1.5 → sample 2
    CHECK (b.getNumChannels() == 2);
    CHECK (b.getNumSamples() == 2000);
    CHECK (b.getSample (0, 0) == 0.0f);
    CHECK (b.getSample (0, 1) == 0.0f);
    for (int i = 0; i < static_cast<int> (0.025 * sr); ++i)
    {
        const auto t = static_cast<float> (i) / static_cast<float> (sr);
        const auto expected = 0.6f * std::sin (2 * juce::MathConstants<float>::pi * 1600.0f * t) * std::exp (-t * 160);
        REQUIRE (b.getSample (0, 2 + i) == expected);
        REQUIRE (b.getSample (1, 2 + i) == expected);
    }
    CHECK (b.getSample (0, 2 + static_cast<int> (0.025 * sr)) == 0.0f);
}

TEST_CASE ("ClickTrack: a click across a chunk boundary is written whole", "[audio][metronome]")
{
    TempDirectory dir;
    const auto file = dir / "long.wav";
    const auto chunk = 1 << 20;
    const auto beat = (chunk - 100) / sr; // starts 100 frames before the second chunk
    const juce::int64 frames = chunk + 44100;
    ClickTrack::write (file, { beat }, {}, {}, frames, sr);
    const auto written = gc::test::readAll (file).buffer;
    const auto expected = ClickTrack::buffer ({ beat }, {}, {}, frames, sr);
    REQUIRE (written.getNumSamples() == frames);
    for (int i = chunk - 200; i < chunk + 2000; ++i)
        REQUIRE (std::abs (written.getSample (0, i) - expected.getSample (0, i)) < 1e-6f);
    CHECK (written.getMagnitude (0, chunk - 100, 1200) > 0.2f);
}

// MARK: - MetronomePlaybackTests

TEST_CASE ("Metronome: clicks stay on the grid after a seek", "[audio][metronome]")
{
    TempDirectory dir;
    PlaybackEngine p;
    loadPlayer (p, dir, false);
    p.setMetronomeEnabled (true);
    p.seek (1.0);
    p.play();
    const auto found = onsets (p.renderOffline (1.3));
    // Beats at 1.25, 1.75 and 2.25 s → 0.25, 0.75 and 1.25 s into the render.
    REQUIRE (found.size() == 3);
    const std::vector<double> expected { 0.25, 0.75, 1.25 };
    for (size_t i = 0; i < found.size(); ++i)
        CHECK (std::abs (found[i] - expected[i]) < 0.02);
}

TEST_CASE ("Metronome: a disabled metronome is silent", "[audio][metronome]")
{
    TempDirectory dir;
    PlaybackEngine p;
    loadPlayer (p, dir, false);
    p.setMetronomeEnabled (false);
    p.play();
    CHECK (onsets (p.renderOffline (1.5)).empty());
    // …and it can be switched on while playing.
    p.setMetronomeEnabled (true);
    CHECK (onsets (p.renderOffline (1.0)).size() == 2); // 1.75 and 2.25 s
}

TEST_CASE ("Metronome: the count-in plays beats before the song starts", "[audio][metronome]")
{
    TempDirectory dir;
    PlaybackEngine p;
    loadPlayer (p, dir, true);
    p.setMetronomeEnabled (false);
    p.setCountIn (CountIn (4, 120));
    p.seek (1.0);
    p.play();
    const auto a = chords ({ { 0, 3, Chord (9, true), 1 } });
    const auto first = p.renderOffline (1.0);
    const auto cue = p.chordGuide (a, 0);
    CHECK (! cue.current.has_value());
    REQUIRE (cue.next.has_value());
    CHECK (cue.next->chord.name() == "Am");
    CHECK (std::abs (cue.secondsRemaining.value_or (0) - 1) < 0.01);
    CHECK (std::abs (p.currentTime() - 1.0) < 0.001); // still counting in
    CHECK (onsets (first).size() == 2); // clicks at 0 and 0.5 s
    (void) p.renderOffline (1.5);
    const auto playing = p.chordGuide (a, 0);
    REQUIRE (playing.current.has_value());
    CHECK (playing.current->chord.name() == "Am");
    CHECK (std::abs (p.currentTime() - 1.5) < 0.02); // song started at 2.0 s
}

TEST_CASE ("Metronome: refreshing the same click file does not skip the count-in", "[audio][metronome]")
{
    TempDirectory dir;
    PlaybackEngine p;
    loadPlayer (p, dir, false);
    p.setCountIn (CountIn (4, 120));
    p.play();
    (void) p.renderOffline (0.25);
    p.setClickTrack (dir / "click.wav");
    (void) p.renderOffline (1);
    CHECK (p.currentTime() == 0);
    (void) p.renderOffline (1);
    CHECK (std::abs (p.currentTime() - 0.25) < 0.02);
}

TEST_CASE ("Metronome: the guide tracks rate, seek, pause and the audio loop wrap", "[audio][metronome]")
{
    TempDirectory dir;
    PlaybackEngine p;
    loadPlayer (p, dir, false);
    const auto a = chords ({ { 0, 2, Chord (2, false), 1 }, { 2, 4, Chord (9, true), 1 } });
    p.setLoop (LoopRegion::make (1.25, 3));
    p.setRate (0.5f);
    p.seek (2.5);
    p.play();
    (void) p.renderOffline (0.8);
    const auto before = p.chordGuide (a, 0);
    REQUIRE ((before.current.has_value() && before.next.has_value()));
    CHECK (before.current->chord.name() == "Am");
    CHECK (before.next->chord.name() == "D");
    CHECK (std::abs (before.secondsRemaining.value_or (0) - 0.2) < 0.01);
    (void) p.renderOffline (0.25);
    const auto after = p.chordGuide (a, 0);
    CHECK (after.isOnset);
    REQUIRE (after.current.has_value());
    CHECK (after.current->chord.name() == "D");
    p.pause();
    p.seek (1.75);
    const auto paused = p.chordGuide (a, 1);
    REQUIRE (paused.next.has_value());
    CHECK (paused.next->chord.name() == "Bbm");
    CHECK (paused.secondsRemaining == 0.5);
}

TEST_CASE ("Metronome: song audio starts exactly after the count-in", "[audio][metronome]")
{
    TempDirectory dir;
    PlaybackEngine p;
    loadPlayer (p, dir, true);
    p.setMetronomeEnabled (false);
    p.setClickVolume (0); // only the stem is audible
    p.setCountIn (CountIn (2, 120));
    p.play();
    const auto found = onsets (p.renderOffline (2), sr, 0.1f);
    REQUIRE (! found.empty());
    CHECK (std::abs (found.front() - 1.0) < 0.02);
}

TEST_CASE ("Metronome: the visual click follows the audio including mute, speed, loop and pause", "[audio][metronome]")
{
    TempDirectory dir;
    PlaybackEngine p;
    loadPlayer (p, dir, false);
    const auto g = grid();
    p.setRate (0.5f);
    p.setLoop (LoopRegion::make (0, 1));
    p.play();
    CHECK (p.metronomeBeat (g) == std::nullopt);
    p.setMetronomeEnabled (true);
    p.setClickVolume (0);
    (void) p.renderOffline (0.4);
    CHECK (p.metronomeBeat (g) == std::nullopt);
    (void) p.renderOffline (0.12);
    const auto first = p.metronomeBeat (g);
    REQUIRE (first.has_value());
    CHECK ((first->number == 1 && first->isDownbeat() && first->pulse > 0.7));
    (void) p.renderOffline (0.25);
    REQUIRE (p.metronomeBeat (g).has_value());
    CHECK (p.metronomeBeat (g)->pulse == 0);
    (void) p.renderOffline (0.75);
    REQUIRE (p.metronomeBeat (g).has_value());
    CHECK (p.metronomeBeat (g)->number == 2);
    (void) p.renderOffline (1);
    REQUIRE (p.metronomeBeat (g).has_value());
    CHECK (p.metronomeBeat (g)->number == 1);
    p.setMetronomeEnabled (false);
    CHECK (p.metronomeBeat (g) == std::nullopt);
    p.setMetronomeEnabled (true);
    p.pause();
    CHECK (p.metronomeBeat (g) == std::nullopt);
}

TEST_CASE ("Metronome: a two-bar count-in shows and accents each bar even with the song click off", "[audio][metronome]")
{
    TempDirectory dir;
    PlaybackEngine p;
    loadPlayer (p, dir, false);
    const auto g = grid();
    p.setCountIn (CountIn (8, 120));
    p.seek (1.5);
    p.play();
    const auto first = p.metronomeBeat (g);
    REQUIRE (first.has_value());
    CHECK ((first->isCountingIn && first->number == 1));
    const auto audio = p.renderOffline (2.02);
    const auto secondBar = p.metronomeBeat (g);
    REQUIRE (secondBar.has_value());
    CHECK ((secondBar->isCountingIn && secondBar->isDownbeat()));
    // The output chain can shift phase. Check the click frequencies.
    for (const int start : { 0, 88200 })
        CHECK (strength (audio, 1600, start) > strength (audio, 1000, start));
    CHECK (strength (audio, 1000, 22050) > strength (audio, 1600, 22050));
    (void) p.renderOffline (1.5);
    REQUIRE (p.metronomeBeat (g).has_value());
    CHECK (p.metronomeBeat (g)->number == 4);
    (void) p.renderOffline (0.6);
    CHECK (p.metronomeBeat (g) == std::nullopt);
}

TEST_CASE ("Metronome: the adaptive click follows the irregular grid after seeking", "[audio][metronome]")
{
    TempDirectory dir;
    PlaybackEngine p;
    loadPlayer (p, dir, false);
    auto a = grid();
    a.detectedBeats = { 0.25, 0.75, 1.25, 1.7, 2.1, 2.5, 2.9, 3.3, 3.7 };
    const auto file = dir.file().getChildFile (a.clickTrackFileName());
    const auto partial = file.withFileExtension (file.getFileExtension().substring (1) + ".partial");
    const auto clicks = a.clickGrid (p.duration());
    ClickTrack::write (partial, clicks.beats, clicks.downbeats, clicks.groups, p.length(), p.sampleRate());
    REQUIRE (partial.moveFileTo (file));
    p.setClickTrack (file);
    p.setMetronomeEnabled (true);
    p.seek (1);
    p.play();
    const auto found = onsets (p.renderOffline (1.12));
    REQUIRE (found.size() == 3);
    const std::vector<double> expected { 0.25, 0.7, 1.1 };
    for (size_t i = 0; i < found.size(); ++i)
        CHECK (std::abs (found[i] - expected[i]) < 0.02);
    const auto light = p.metronomeBeat (a);
    REQUIRE (light.has_value());
    CHECK ((light->number == 1 && light->pulse > 0.75));
}

TEST_CASE ("Metronome: the count-in and displayed tempo use the loop-entry tempo", "[audio][metronome]")
{
    TempDirectory dir;
    PlaybackEngine p;
    loadPlayer (p, dir, false);
    auto a = grid();
    a.detectedBeats = { 0.25, 0.75, 1.25, 1.75, 2.15, 2.55, 2.95, 3.35, 3.75 };
    CHECK (std::abs (a.practiceBPM (0.5, 1.75) - 75) < 0.01);
    p.setCountIn (CountIn (1, a));
    p.setLoop (LoopRegion::make (1.75, 3.8));
    p.play();
    const auto found = onsets (p.renderOffline (1.22));
    REQUIRE (found.size() == 4);
    const std::vector<double> expected { 0.0, 0.4, 0.8, 1.2 };
    for (size_t i = 0; i < found.size(); ++i)
        CHECK (std::abs (found[i] - expected[i]) < 0.02);
    const auto light = p.metronomeBeat (a);
    REQUIRE (light.has_value());
    CHECK ((light->number == 4 && light->pulse > 0.75 && light->isCountingIn));
    (void) p.renderOffline (0.48);
    CHECK (std::abs (p.currentTime() - 1.85) < 0.02);
}

TEST_CASE ("Metronome: a compound count-in lights and sounds the same subdivision", "[audio][metronome]")
{
    TempDirectory dir;
    PlaybackEngine p;
    loadPlayer (p, dir, false);
    auto song = grid();
    song.detectedMeter = MeterEstimate { Meter::sixEight, 0, 3, 1 };
    p.setCountIn (CountIn (1, song));
    p.play();
    const auto clicks = onsets (p.renderOffline (0.52));
    REQUIRE (clicks.size() == 4);
    for (size_t i = 0; i < clicks.size(); ++i)
        CHECK (std::abs (clicks[i] - static_cast<double> (i) / 6) < 0.015);
    const auto light = p.metronomeBeat (song);
    REQUIRE (light.has_value());
    CHECK ((light->number == 4 && light->pulse > 0.75 && light->isCountingIn));
    (void) p.renderOffline (0.58);
    CHECK (std::abs (p.currentTime() - 0.1) < 0.02);
}

// MARK: - New

TEST_CASE ("Metronome: a count-in without a tempo is skipped", "[audio][metronome]")
{
    TempDirectory dir;
    PlaybackEngine p;
    loadPlayer (p, dir, true);
    p.setCountIn (CountIn (4, 0));
    p.play();
    (void) p.renderOffline (0.5);
    CHECK (std::abs (p.currentTime() - 0.5) < 0.001);
}

TEST_CASE ("Metronome: pausing during the count-in resumes with a whole count-in", "[audio][metronome]")
{
    TempDirectory dir;
    PlaybackEngine p;
    loadPlayer (p, dir, true);
    p.setMetronomeEnabled (false);
    p.setCountIn (CountIn (2, 120));
    p.seek (2.0);
    p.play();
    (void) p.renderOffline (0.7);
    p.pause();
    CHECK (p.currentTime() == 2.0);
    p.play();
    const auto found = onsets (p.renderOffline (1.5), sr, 0.1f);
    REQUIRE (found.size() >= 3);
    CHECK (std::abs (found[0] - 0.0) < 0.01); // count-in clicks at 0 and 0.5 s
    CHECK (std::abs (found[1] - 0.5) < 0.01);
    CHECK (std::abs (found[2] - 1.0) < 0.02); // then the stem
    CHECK (std::abs (p.currentTime() - 2.5) < 0.02);
}

TEST_CASE ("Metronome: the click lane follows a loop", "[audio][metronome]")
{
    TempDirectory dir;
    PlaybackEngine p;
    loadPlayer (p, dir, false);
    p.setMetronomeEnabled (true);
    p.setLoop (LoopRegion::make (0.5, 1.5)); // one click at 0.75 and one at 1.25 per pass
    p.play();
    const auto found = onsets (p.renderOffline (2.1));
    // Passes start at 0, 1 and 2 s of output: clicks at 0.25, 0.75, 1.25, 1.75.
    REQUIRE (found.size() == 4);
    const std::vector<double> expected { 0.25, 0.75, 1.25, 1.75 };
    for (size_t i = 0; i < found.size(); ++i)
        CHECK (std::abs (found[i] - expected[i]) < 0.01);
}
