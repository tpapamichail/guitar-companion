// Port of the speed/pitch tests of PracticeTransportTests.swift
// (`speedChangesHowFastTheSongAdvances`, `speedChangeKeepsThePitch`,
// `pitchShiftByAnOctave`, `rateAndPitchAreClampedToSupportedRanges`,
// `stemsStayAlignedWhileSlowedDown`) and of LyricsTests
// `followsSampleRoundedSeeksPlaybackSpeedAndLoopWrap` (deferred by WP10).
// New (decision 13 fixed by test): the audible clock matches the sound at reduced
// speed, a speed change while playing keeps the playhead on the sound, a device
// running at another sample rate than the song, stretched playback reaches the
// end of the song, and unity speed/pitch leaves the audio untouched.
#include <catch2/catch_test_macros.hpp>

#include "gc/analysis/Lyrics.h"
#include "gc/audio/ClickTrack.h"
#include "gc/audio/PlaybackEngine.h"
#include "support/AudioTestSupport.h"

#include <cmath>
#include <optional>
#include <vector>

using gc::Lyrics;
using gc::LoopRegion;
using gc::StemKind;
using gc::audio::ClickTrack;
using gc::audio::PlaybackEngine;
using gc::test::TempDirectory;
using gc::test::writeTone;
using gc::test::zeroCrossingFrequency;

namespace
{
constexpr double sr = 44100.0;
constexpr float twoPi = 2.0f * juce::MathConstants<float>::pi;

float rms (const juce::AudioBuffer<float>& b, int from = 0)
{
    const auto n = b.getNumSamples();
    if (n <= from)
        return 0;
    double sum = 0;
    for (int i = from; i < n; ++i)
        sum += static_cast<double> (b.getSample (0, i)) * b.getSample (0, i);
    return static_cast<float> (std::sqrt (sum / (n - from)));
}

float envelopeTone (juce::int64 i, double rate)
{
    const auto t = static_cast<float> (i) / static_cast<float> (rate);
    return 0.3f * std::sin (twoPi * 220 * t) * (0.5f + 0.5f * std::sin (twoPi * 1.3f * t));
}

void loadCancelling (PlaybackEngine& player, const TempDirectory& dir, double seconds = 4)
{
    const auto a = dir / "vocals.wav", b = dir / "instrumental.wav";
    writeTone (a, seconds, sr, 2, envelopeTone);
    writeTone (b, seconds, sr, 2, [] (juce::int64 i, double rate) { return -envelopeTone (i, rate); });
    player.load ({ { StemKind::vocals, a }, { StemKind::instrumental, b } });
}

void loadTone (PlaybackEngine& player, const TempDirectory& dir, double sampleRate = sr)
{
    const auto a = dir / "tone.wav";
    writeTone (a, 4, sampleRate); // 440 Hz
    player.load ({ { StemKind::guitar, a } });
}

/** A stem with a 1 kHz click every 0.5 s from 0.25 s. */
void loadClicks (PlaybackEngine& player, const TempDirectory& dir, double seconds = 6)
{
    const auto file = dir / "clicks.wav";
    std::vector<double> beats;
    for (double t = 0.25; t < seconds; t += 0.5)
        beats.push_back (t);
    ClickTrack::write (file, beats, {}, {}, static_cast<juce::int64> (seconds * sr), sr);
    player.load ({ { StemKind::drums, file } });
}

/** Output frames where the 2 ms RMS of channel 0 first rises above `threshold` after silence. */
std::vector<int> onsetFrames (const juce::AudioBuffer<float>& b, float threshold = 0.05f)
{
    const auto win = 88;
    std::vector<int> result;
    bool active = false;
    for (int i = 0; i + win < b.getNumSamples(); i += 8)
    {
        float sum = 0;
        for (int j = i; j < i + win; ++j)
            sum += b.getSample (0, j) * b.getSample (0, j);
        const auto loud = std::sqrt (sum / win) > threshold;
        if (loud && ! active)
            result.push_back (i);
        active = loud;
    }
    return result;
}

/** Renders `seconds` in device blocks of `block` frames, like an audio callback. */
juce::AudioBuffer<float> runDevice (PlaybackEngine& engine, double seconds, double deviceRate, int block = 512)
{
    const auto frames = static_cast<int> (seconds * deviceRate);
    juce::AudioBuffer<float> out (2, frames);
    for (int start = 0; start < frames; start += block)
        engine.render (out, start, std::min (block, frames - start));
    return out;
}
} // namespace

TEST_CASE ("speed changes how fast the song advances", "[audio][transport][rate]")
{
    for (const auto rate : { 0.5f, 0.75f, 1.5f })
    {
        INFO ("rate " << rate);
        TempDirectory dir;
        PlaybackEngine player;
        loadTone (player, dir);
        player.setRate (rate);
        player.play();
        (void) player.renderOffline (1);
        CHECK (std::abs (player.currentTime() - rate) < 0.05);
    }
}

TEST_CASE ("a speed change keeps the pitch", "[audio][transport][rate]")
{
    TempDirectory dir;
    PlaybackEngine player;
    loadTone (player, dir);
    player.setRate (0.5f);
    player.play();
    const auto out = player.renderOffline (1.5);
    CHECK (std::abs (zeroCrossingFrequency (out, sr, 22050, out.getNumSamples()) - 440) < 10);
    CHECK (std::abs (player.currentTime() - 0.75) < 0.05); // new: it did slow down
}

TEST_CASE ("pitch shift by an octave", "[audio][transport][rate]")
{
    TempDirectory dir;
    PlaybackEngine player;
    loadTone (player, dir);
    player.setPitchSemitones (12);
    player.play();
    const auto out = player.renderOffline (1.5);
    CHECK (std::abs (zeroCrossingFrequency (out, sr, 22050, out.getNumSamples()) - 880) < 15);
    CHECK (std::abs (player.currentTime() - 1.5) < 0.05); // tempo unchanged
}

TEST_CASE ("rate and pitch are clamped to the supported ranges", "[audio][transport][rate]")
{
    TempDirectory dir;
    PlaybackEngine player;
    loadTone (player, dir);
    player.setRate (3);
    player.setPitchSemitones (-40);
    CHECK (player.rate() == 1.5f);
    CHECK (player.pitchSemitones() == -12.0f);
    player.setRate (0.1f);
    player.setPitchSemitones (40);
    CHECK (player.rate() == 0.5f);
    CHECK (player.pitchSemitones() == 12.0f);
}

TEST_CASE ("stems stay aligned while slowed down", "[audio][transport][rate]")
{
    TempDirectory dir;
    PlaybackEngine player;
    loadCancelling (player, dir);
    player.setRate (0.7f);
    player.play();
    (void) player.renderOffline (0.4);
    player.seek (1.3);
    CHECK (rms (player.renderOffline (0.8)) < 1e-4f);
}

TEST_CASE ("lyrics follow sample-rounded seeks, playback speed and the loop wrap", "[audio][transport][rate]")
{
    TempDirectory dir;
    PlaybackEngine player;
    loadTone (player, dir);
    const auto rows = Lyrics ("[00:01.001]First\n[00:01.5]Second\n[00:02]Third").lines();
    player.seek (1.001);
    CHECK (player.lyricIndex (rows) == std::optional<std::size_t> (0));
    const auto loop = LoopRegion::make (1, 2);
    REQUIRE (loop.has_value());
    CHECK (loop->contains (1));
    CHECK (! loop->contains (2));
    player.setLoop (loop);
    player.setRate (0.5f);
    player.play();
    (void) player.renderOffline (1.2);
    CHECK (player.lyricIndex (rows) == std::optional<std::size_t> (1));
    (void) player.renderOffline (1);
    CHECK (player.lyricIndex (rows) == std::optional<std::size_t> (0));
}

// MARK: - New

TEST_CASE ("unity speed and pitch leave the audio untouched", "[audio][transport][rate]")
{
    TempDirectory dir;
    PlaybackEngine player;
    loadTone (player, dir);
    // Away from unity and back again before playing: no stretcher is left in the chain.
    player.setRate (0.8f);
    player.setPitchSemitones (3);
    player.setRate (1);
    player.setPitchSemitones (0);
    player.play();
    const auto out = player.renderOffline (0.5);
    const auto source = gc::test::readAll (dir / "tone.wav").buffer;
    const auto latency = player.latencyFrames(); // the limiter delays, bit-exact below its ceiling
    for (int i = latency; i < out.getNumSamples(); ++i)
        REQUIRE (out.getSample (0, i) == source.getSample (0, i - latency));
    CHECK (rms (out) > 0.1f);
}

TEST_CASE ("the device latency delays the audible clock by latency × speed", "[audio][transport][rate]")
{
    TempDirectory dir;
    PlaybackEngine player;
    loadTone (player, dir);
    const auto rows = Lyrics ("[00:00.50]A\n[00:01.00]B").lines();
    player.setDeviceLatencyFrames (static_cast<int> (0.4 * sr));
    player.setRate (0.5f);
    player.play();
    (void) player.renderOffline (2.2); // playhead 1.1 s; heard 1.1 − 0.4 · 0.5 = 0.9 s
    CHECK (std::abs (player.currentTime() - 1.1) < 0.001);
    CHECK (player.lyricIndex (rows) == std::optional<std::size_t> (0));
    (void) player.renderOffline (0.4); // playhead 1.3 s; heard 1.1 s
    CHECK (player.lyricIndex (rows) == std::optional<std::size_t> (1));
    // songTime is the render clock's song time: the latency is the caller's (TakeAlignment).
    const auto now = player.songTime (player.renderClock());
    REQUIRE (now.has_value());
    CHECK (std::abs (*now - 1.3) < 0.001);
}

TEST_CASE ("the audible clock matches the sound at reduced speed", "[audio][transport][rate]")
{
    for (const auto rate : { 0.5f, 0.75f, 1.0f, 1.25f })
    {
        INFO ("rate " << rate);
        TempDirectory dir;
        PlaybackEngine player;
        loadClicks (player, dir);
        player.setRate (rate);
        player.seek (1.0);
        player.play();
        const auto out = player.renderOffline (1.6);
        // A click at song time T is heard (output frame `latencyFrames` later) when
        // song time T has advanced by (T − 1.0) / rate of output time.
        const auto found = onsetFrames (out);
        REQUIRE (found.size() >= 2);
        for (size_t i = 0; i < 2; ++i)
        {
            const auto songTime = 1.25 + 0.5 * static_cast<double> (i);
            const auto expected = (songTime - 1.0) / rate * sr + player.latencyFrames();
            CHECK (std::abs (found[i] - expected) < 0.003 * sr);
        }
        // songTime(renderSample) agrees with the same timeline.
        const auto heard = player.songTime (player.renderClock() - player.latencyFrames());
        REQUIRE (heard.has_value());
        CHECK (std::abs (*heard - (1.0 + 1.6 * rate) + static_cast<double> (player.latencyFrames()) * rate / sr) < 0.001);
    }
}

TEST_CASE ("a speed change while playing keeps the playhead on the sound", "[audio][transport][rate]")
{
    TempDirectory dir;
    PlaybackEngine player;
    loadClicks (player, dir, 8);
    player.setRate (1.25f);
    player.play();
    (void) player.renderOffline (1.0);
    player.setRate (0.5f);
    (void) player.renderOffline (0.9); // settle at the new speed: 1.25 + 0.45 = 1.7 s
    const auto from = player.currentTime();
    CHECK (std::abs (from - 1.7) < 0.001);
    const auto out = player.renderOffline (1.2);
    // The next clicks at song times 0.25 + 0.5 k after `from` arrive where the playhead says.
    auto next = 0.25;
    while (next <= from)
        next += 0.5;
    const auto found = onsetFrames (out);
    REQUIRE (! found.empty());
    const auto expected = (next - from) / 0.5 * sr + player.latencyFrames();
    CHECK (std::abs (found.front() - expected) < 0.004 * sr);
}

TEST_CASE ("a device at another sample rate plays at the right speed and pitch", "[audio][transport][rate]")
{
    TempDirectory dir;
    PlaybackEngine player;
    loadTone (player, dir); // 44.1 kHz song
    player.prepareToPlay (48000, 512);
    player.play();
    const auto out = runDevice (player, 1.5, 48000);
    CHECK (std::abs (zeroCrossingFrequency (out, 48000, 24000, out.getNumSamples()) - 440) < 5);
    CHECK (std::abs (player.currentTime() - 1.5) < 0.01);
    player.setRate (0.5f);
    (void) runDevice (player, 1.0, 48000);
    CHECK (std::abs (player.currentTime() - 2.0) < 0.02);

    // The other way round: a 48 kHz song on a 44.1 kHz device.
    TempDirectory other;
    PlaybackEngine high;
    loadTone (high, other, 48000);
    high.prepareToPlay (sr, 333);
    high.setPitchSemitones (12);
    high.play();
    const auto shifted = runDevice (high, 1.0, sr, 333);
    CHECK (std::abs (zeroCrossingFrequency (shifted, sr, 22050, shifted.getNumSamples()) - 880) < 15);
    CHECK (std::abs (high.currentTime() - 1.0) < 0.01);
}

TEST_CASE ("stretched playback reaches the end of the song", "[audio][transport][rate]")
{
    TempDirectory dir;
    PlaybackEngine player;
    loadTone (player, dir);
    int finished = 0;
    player.onPlaybackFinished = [&finished] { ++finished; };
    player.setRate (1.5f);
    player.seek (3.0);
    player.play();
    (void) player.renderOffline (0.6); // 0.9 s of song
    player.dispatchNotifications();
    CHECK (finished == 0);
    CHECK (player.isPlaying());
    const auto tail = player.renderOffline (0.2);
    player.dispatchNotifications();
    CHECK (finished == 1);
    CHECK (! player.isPlaying());
    CHECK (player.currentTime() == player.duration());
    CHECK (rms (tail) > 0.1f); // the song's last 0.1 s
    // Silence after the end.
    CHECK (rms (player.renderOffline (0.1)) < 1e-5f);
}

TEST_CASE ("a seek while stretching restarts the stretcher at the new position", "[audio][transport][rate]")
{
    TempDirectory dir;
    PlaybackEngine player;
    loadClicks (player, dir);
    player.setRate (0.5f);
    player.play();
    (void) player.renderOffline (0.3);
    player.seek (2.2);
    const auto out = player.renderOffline (0.3);
    // Next click at 2.25 s of song: 0.05 s of song → 0.1 s of output. Nothing from before the seek.
    const auto found = onsetFrames (out);
    REQUIRE (found.size() == 1);
    CHECK (std::abs (found.front() - (0.1 * sr + player.latencyFrames())) < 0.003 * sr);
    CHECK (std::abs (player.currentTime() - 2.35) < 0.002);
}

TEST_CASE ("stretched playback starts and seeks without a gap", "[audio][transport][rate]")
{
    TempDirectory dir;
    PlaybackEngine player;
    loadTone (player, dir);
    player.setRate (0.75f);
    player.play();
    // The output seek pre-rolls the stretcher: sound from the first frame after the limiter.
    const auto first = player.renderOffline (0.03);
    CHECK (rms (first, player.latencyFrames() + 16) > 0.25f);
    player.seek (2.0);
    const auto afterSeek = player.renderOffline (0.03);
    CHECK (rms (afterSeek, player.latencyFrames() + 16) > 0.25f);
}
