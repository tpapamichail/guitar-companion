// Port of MultitrackPlayerTests.swift (all 11 tests) onto gc::audio::PlaybackEngine,
// plus StudioExperienceTests `meterReadsBothChannelsAndAppliesFader` (StemMeter) and
// new tests for the pan law, meters, the end-of-song notification, load errors and
// the Limiter. Offline rendering goes through the engine's own render callback.
#include <catch2/catch_test_macros.hpp>

#include "gc/audio/Limiter.h"
#include "gc/audio/PlaybackEngine.h"
#include "gc/audio/StemMeter.h"
#include "support/AudioTestSupport.h"

#include <array>
#include <cmath>
#include <string>
#include <vector>

using gc::MixerState;
using gc::StemKind;
using gc::audio::Limiter;
using gc::audio::PlaybackEngine;
using gc::audio::PlayerError;
using gc::audio::StemMeter;
using gc::test::TempDirectory;
using gc::test::writeTone;

namespace
{
constexpr double rate = 44100.0;
constexpr float twoPi = 2.0f * juce::MathConstants<float>::pi;

float rms (const juce::AudioBuffer<float>& buffer)
{
    const auto n = buffer.getNumSamples();
    if (n == 0)
        return 0;
    double sum = 0;
    for (int c = 0; c < buffer.getNumChannels(); ++c)
        for (int i = 0; i < n; ++i)
            sum += static_cast<double> (buffer.getSample (c, i)) * buffer.getSample (c, i);
    return static_cast<float> (std::sqrt (sum / (n * buffer.getNumChannels())));
}

/** A tone with a non-periodic envelope so that any misalignment between stems is audible. */
float envelopeTone (juce::int64 i, double sr)
{
    const auto t = static_cast<float> (i) / static_cast<float> (sr);
    return 0.3f * std::sin (twoPi * 220 * t) * (0.5f + 0.5f * std::sin (twoPi * 1.3f * t));
}

/** vocals = s(t), instrumental = −s(t): perfectly aligned playback sums to silence. */
std::map<StemKind, juce::File> makeCancellingStems (const TempDirectory& dir)
{
    const auto a = dir / "vocals.wav", b = dir / "instrumental.wav";
    writeTone (a, 2, rate, 2, envelopeTone);
    writeTone (b, 2, rate, 2, [] (juce::int64 i, double sr) { return -envelopeTone (i, sr); });
    return { { StemKind::vocals, a }, { StemKind::instrumental, b } };
}

/** A constant on every channel (for exact gain measurements). */
gc::test::SampleFunction constant (float value)
{
    return [value] (juce::int64, double) { return value; };
}
} // namespace

TEST_CASE ("stems play sample-aligned", "[audio][player]")
{
    TempDirectory dir;
    PlaybackEngine player;
    player.load (makeCancellingStems (dir));
    player.play();
    const auto out = player.renderOffline (1);
    CHECK (out.getNumSamples() == 44100);
    CHECK (rms (out) < 1e-5f);
    CHECK (player.isPlaying());
}

TEST_CASE ("stems stay aligned after seeking during playback", "[audio][player]")
{
    TempDirectory dir;
    PlaybackEngine player;
    player.load (makeCancellingStems (dir));
    player.play();
    (void) player.renderOffline (0.3);
    player.seek (1.1137);
    const auto out = player.renderOffline (0.5);
    CHECK (out.getNumSamples() > 0);
    CHECK (rms (out) < 1e-5f);
    CHECK (std::abs (player.currentTime() - 1.6137) < 0.01);
}

TEST_CASE ("stems stay aligned after pause and resume", "[audio][player]")
{
    TempDirectory dir;
    PlaybackEngine player;
    player.load (makeCancellingStems (dir));
    player.play();
    (void) player.renderOffline (0.25);
    player.pause();
    CHECK_FALSE (player.isPlaying());
    player.play();
    const auto out = player.renderOffline (0.5);
    CHECK (out.getNumSamples() > 0);
    CHECK (rms (out) < 1e-5f);
    CHECK (std::abs (player.currentTime() - 0.75) < 0.01);
}

TEST_CASE ("muting one stem breaks the cancellation", "[audio][player]")
{
    TempDirectory dir;
    PlaybackEngine player;
    player.load (makeCancellingStems (dir));
    MixerState mixer ({ StemKind::vocals, StemKind::instrumental });
    mixer[StemKind::instrumental].isMuted = true;
    player.apply (mixer);
    player.play();
    CHECK (rms (player.renderOffline (1)) > 0.05f);
}

TEST_CASE ("solo and volume are applied", "[audio][player]")
{
    TempDirectory dir;
    PlaybackEngine player;
    player.load (makeCancellingStems (dir));
    MixerState mixer ({ StemKind::vocals, StemKind::instrumental });
    mixer[StemKind::vocals].isSoloed = true;
    player.apply (mixer);
    player.play();
    const auto full = rms (player.renderOffline (1));
    mixer[StemKind::vocals].volume = 0.5f;
    player.apply (mixer);
    player.seek (0);
    const auto half = rms (player.renderOffline (1));
    REQUIRE (full > 0.05f);
    CHECK (std::abs (half / full - 0.5f) < 0.02f);
}

/** The clip-protection limiter must not "pump": a stem whose level alternates
    between loud (but below full scale) and quiet passages plays back at unity gain. */
TEST_CASE ("playback gain is constant below full scale", "[audio][player]")
{
    TempDirectory dir;
    constexpr double segment = 0.5;
    const std::array<float, 6> levels { 0.9f, 0.1f, 0.7f, 0.05f, 0.9f, 0.2f };
    const auto file = dir / "vocals.wav";
    writeTone (file, segment * levels.size(), rate, 2,
               [&levels] (juce::int64 i, double sr)
               {
                   const auto t = static_cast<double> (i) / sr;
                   const auto k = std::min (static_cast<size_t> (t / segment), levels.size() - 1);
                   return levels[k] * static_cast<float> (std::sin (2 * juce::MathConstants<double>::pi * 440 * t));
               });
    PlaybackEngine player;
    player.load ({ { StemKind::vocals, file } });
    player.play();
    const auto out = player.renderOffline (segment * levels.size());
    std::vector<double> gains;
    for (size_t k = 0; k < levels.size(); ++k)
    {
        // Middle half of each segment, clear of transitions and latency.
        const auto from = static_cast<int> ((static_cast<double> (k) + 0.25) * segment * rate);
        const auto to = static_cast<int> ((static_cast<double> (k) + 0.75) * segment * rate);
        double sum = 0;
        for (int i = from; i < to; ++i)
            sum += static_cast<double> (out.getSample (0, i)) * out.getSample (0, i);
        const auto measured = std::sqrt (sum / (to - from));
        gains.push_back (20 * std::log10 (measured / (levels[k] / std::sqrt (2.0))));
    }
    for (const auto gain : gains)
    {
        INFO ("segment gain (dB): " << gain);
        CHECK (std::abs (gain) < 0.5);
    }
}

TEST_CASE ("replacing a stem keeps position and alignment", "[audio][player]")
{
    TempDirectory dir;
    const auto stems = makeCancellingStems (dir);
    const auto copy = dir / "vocals-copy.wav";
    REQUIRE (stems.at (StemKind::vocals).copyFileTo (copy));
    PlaybackEngine player;
    player.load (stems);
    player.play();
    (void) player.renderOffline (0.4);
    const auto before = player.currentTime();
    player.replaceStems ({ { StemKind::vocals, copy }, { StemKind::instrumental, stems.at (StemKind::instrumental) } });
    CHECK (player.isPlaying());
    CHECK (std::abs (player.currentTime() - before) < 0.01);
    // Still sample-aligned with the instrumental: the two cancel out.
    const auto out = player.renderOffline (0.5);
    CHECK (out.getNumSamples() > 0);
    CHECK (rms (out) < 1e-5f);
    CHECK (std::abs (player.currentTime() - before - 0.5) < 0.01);
}

TEST_CASE ("replacing a stem rejects a mismatched file", "[audio][player]")
{
    TempDirectory dir;
    PlaybackEngine player;
    player.load (makeCancellingStems (dir));
    const auto shortFile = dir / "short.wav";
    writeTone (shortFile, 1);
    CHECK_THROWS_AS (player.replaceStem (StemKind::vocals, shortFile), PlayerError);
    CHECK_THROWS_AS (player.replaceStem (StemKind::guitar, shortFile), PlayerError);
    // A mono replacement for a stereo stem is rejected too (channel count).
    const auto mono = dir / "mono.wav";
    writeTone (mono, 2, rate, 1, envelopeTone);
    CHECK_THROWS_AS (player.replaceStem (StemKind::vocals, mono), PlayerError);
    // Nothing was swapped: the stems still cancel.
    player.play();
    CHECK (rms (player.renderOffline (0.5)) < 1e-5f);
}

TEST_CASE ("reports duration and current time", "[audio][player]")
{
    TempDirectory dir;
    PlaybackEngine player;
    player.load (makeCancellingStems (dir));
    CHECK (std::abs (player.duration() - 2) < 0.001);
    player.seek (0.5);
    CHECK (std::abs (player.currentTime() - 0.5) < 0.001);
    player.play();
    (void) player.renderOffline (0.25);
    CHECK (std::abs (player.currentTime() - 0.75) < 0.01);
}

TEST_CASE ("playback stops at the end", "[audio][player]")
{
    TempDirectory dir;
    PlaybackEngine player;
    player.load (makeCancellingStems (dir));
    player.seek (1.9);
    player.play();
    (void) player.renderOffline (0.3);
    CHECK (player.currentTime() <= player.duration());
    CHECK (player.currentTime() > 1.95);
    CHECK_FALSE (player.isPlaying());
}

TEST_CASE ("rejects stems with different lengths", "[audio][player]")
{
    TempDirectory dir;
    const auto a = dir / "a.wav", b = dir / "b.wav";
    writeTone (a, 1);
    writeTone (b, 1.5);
    PlaybackEngine player;
    try
    {
        player.load ({ { StemKind::vocals, a }, { StemKind::instrumental, b } });
        FAIL ("expected PlayerError");
    }
    catch (const PlayerError& error)
    {
        CHECK (error.kind() == PlayerError::Kind::mismatchedStems);
        CHECK (std::string (error.what()) == "Stems are not aligned: instrumental has a different length");
    }
    CHECK_FALSE (player.isLoaded());
}

// MARK: - New in the port

TEST_CASE ("load rejects no stems, other sample rates and unreadable files", "[audio][player]")
{
    TempDirectory dir;
    PlaybackEngine player;
    try
    {
        player.load ({});
        FAIL ("expected PlayerError");
    }
    catch (const PlayerError& error)
    {
        CHECK (error.kind() == PlayerError::Kind::noStems);
        CHECK (std::string (error.what()) == "There are no stems to play.");
    }

    const auto a = dir / "a.wav", b = dir / "b.wav", junk = dir / "junk.wav";
    writeTone (a, 1, 44100);
    writeTone (b, 1, 48000);
    REQUIRE (junk.replaceWithText ("not audio"));
    try
    {
        player.load ({ { StemKind::vocals, a }, { StemKind::bass, b } });
        FAIL ("expected PlayerError");
    }
    catch (const PlayerError& error)
    {
        CHECK (std::string (error.what()) == "Stems are not aligned: bass has a different sample rate");
    }
    try
    {
        player.load ({ { StemKind::vocals, junk } });
        FAIL ("expected PlayerError");
    }
    catch (const PlayerError& error)
    {
        CHECK (error.kind() == PlayerError::Kind::unreadable);
        CHECK (std::string (error.what()) == "The audio file could not be read: " + junk.getFullPathName().toStdString());
    }

    // A failed load keeps the stems that were playing.
    player.load ({ { StemKind::vocals, a } });
    CHECK_THROWS_AS (player.load ({ { StemKind::vocals, junk } }), PlayerError);
    CHECK (player.stems() == std::vector<StemKind> { StemKind::vocals });
    CHECK (player.length() == 44100);
}

/** Recorded from AVAudioMixerNode (offline AVAudioEngine, player node → mixer input,
    constant 0.5 input): left/right gain per pan position for mono and stereo sources. */
TEST_CASE ("lanes pan like AVAudioMixerNode", "[audio][player]")
{
    struct Expected
    {
        float pan, left, right;
    };
    const std::array<Expected, 9> mono { { { -1.0f, 1.0f, 0.0f },
                                           { -0.75f, 0.98078525f, 0.19509032f },
                                           { -0.5f, 0.9238795f, 0.38268343f },
                                           { -0.25f, 0.8314696f, 0.55557024f },
                                           { 0.0f, 0.70710677f, 0.70710677f },
                                           { 0.25f, 0.55557024f, 0.8314696f },
                                           { 0.5f, 0.38268343f, 0.9238795f },
                                           { 0.75f, 0.19509032f, 0.98078525f },
                                           { 1.0f, 0.0f, 1.0f } } };
    const std::array<Expected, 9> stereo { { { -1.0f, 1.0f, 0.0f },
                                             { -0.75f, 1.0f, 0.25f },
                                             { -0.5f, 1.0f, 0.5f },
                                             { -0.25f, 1.0f, 0.75f },
                                             { 0.0f, 1.0f, 1.0f },
                                             { 0.25f, 0.75f, 1.0f },
                                             { 0.5f, 0.5f, 1.0f },
                                             { 0.75f, 0.25f, 1.0f },
                                             { 1.0f, 0.0f, 1.0f } } };
    TempDirectory dir;
    for (const int channels : { 1, 2 })
    {
        const auto file = dir / (channels == 1 ? "mono.wav" : "stereo.wav");
        writeTone (file, 1, rate, channels, constant (0.5f));
        PlaybackEngine player;
        player.load ({ { StemKind::guitar, file } });
        for (const auto& expected : channels == 1 ? mono : stereo)
        {
            MixerState mixer ({ StemKind::guitar });
            mixer[StemKind::guitar].pan = expected.pan;
            player.apply (mixer);
            player.seek (0);
            player.play();
            const auto out = player.renderOffline (0.1);
            player.pause();
            INFO ("channels " << channels << ", pan " << expected.pan);
            CHECK (std::abs (out.getSample (0, 3000) / 0.5f - expected.left) < 1e-5f);
            CHECK (std::abs (out.getSample (1, 3000) / 0.5f - expected.right) < 1e-5f);
        }
        // Like AVAudioMixing, pan is clamped and volume multiplies.
        MixerState mixer ({ StemKind::guitar });
        mixer[StemKind::guitar].pan = 3;
        mixer[StemKind::guitar].volume = 0.5f;
        player.apply (mixer);
        player.seek (0);
        player.play();
        const auto out = player.renderOffline (0.1);
        CHECK (std::abs (out.getSample (0, 3000)) < 1e-6f);
        CHECK (std::abs (out.getSample (1, 3000) - 0.25f) < 1e-6f);
    }
}

TEST_CASE ("master volume scales the mix and is clamped to 0…1", "[audio][player]")
{
    TempDirectory dir;
    const auto file = dir / "bass.wav";
    writeTone (file, 1, rate, 2, constant (0.4f));
    PlaybackEngine player;
    player.load ({ { StemKind::bass, file } });
    MixerState mixer ({ StemKind::bass });
    mixer.masterVolume = 0.25f;
    player.apply (mixer);
    player.play();
    CHECK (std::abs (player.renderOffline (0.1).getSample (0, 3000) - 0.1f) < 1e-6f);
    mixer.masterVolume = 4;
    player.apply (mixer);
    CHECK (std::abs (player.renderOffline (0.1).getSample (1, 3000) - 0.4f) < 1e-6f);
}

TEST_CASE ("meter reads both channels and applies the fader", "[audio][meter]")
{
    std::vector<float> left (32, 0.1f), right (32, -0.5f);
    const std::array<const float*, 2> channels { left.data(), right.data() };
    StemMeter meter;
    CHECK (meter.level (1) == 0);
    meter.measure (channels.data(), 2, 32);
    CHECK (std::abs (meter.level (1) - 0.9f) < 0.001f);
    CHECK (meter.level (0) == 0);
    CHECK (meter.level (2) == 1);
    CHECK (meter.level (0.001f) == 0);
    meter.measure (channels.data(), 2, 0);
    CHECK (meter.level (1) == 0);
}

TEST_CASE ("stem meters follow the playing stems after their fader", "[audio][meter]")
{
    TempDirectory dir;
    const auto stems = makeCancellingStems (dir);
    PlaybackEngine player;
    player.load (stems);
    CHECK (player.meterLevel (StemKind::vocals) == 0);
    player.play();
    (void) player.renderOffline (0.2);
    // The last block (0.107…0.2 s) is near the envelope's maximum at 0.19 s: peak close to 0.3.
    const auto unity = player.meterLevel (StemKind::vocals);
    CHECK (unity > 1 + std::log10 (0.25f) / 3);
    CHECK (unity <= 1 + std::log10 (0.3f) / 3 + 1e-4f);
    MixerState mixer ({ StemKind::vocals, StemKind::instrumental });
    mixer[StemKind::vocals].volume = 0.5f;
    player.apply (mixer);
    CHECK (std::abs (player.meterLevel (StemKind::vocals) - (unity + std::log10 (0.5f) / 3)) < 1e-4f);
    CHECK (player.meterLevel (StemKind::guitar) == 0);
    player.pause();
    CHECK (player.meterLevel (StemKind::vocals) == 0);
}

TEST_CASE ("the end of the song is notified on the message thread", "[audio][player]")
{
    TempDirectory dir;
    PlaybackEngine player;
    player.load (makeCancellingStems (dir));
    int finished = 0;
    player.onPlaybackFinished = [&finished] { ++finished; };
    player.seek (1.9);
    player.play();
    (void) player.renderOffline (0.3);
    CHECK (finished == 0); // only delivered by dispatchNotifications()
    player.dispatchNotifications();
    CHECK (finished == 1);
    player.dispatchNotifications();
    CHECK (finished == 1);
    // Playing again starts from the beginning.
    player.play();
    CHECK (player.isPlaying());
    CHECK (player.currentTime() == 0);
    (void) player.renderOffline (0.1);
    player.dispatchNotifications();
    CHECK (finished == 1);
}

TEST_CASE ("stop rewinds and unload silences", "[audio][player]")
{
    TempDirectory dir;
    PlaybackEngine player;
    player.load (makeCancellingStems (dir));
    MixerState mixer ({ StemKind::vocals, StemKind::instrumental });
    mixer[StemKind::instrumental].isMuted = true;
    player.apply (mixer);
    player.play();
    (void) player.renderOffline (0.5);
    player.stop();
    CHECK_FALSE (player.isPlaying());
    CHECK (player.currentTime() == 0);
    player.play();
    CHECK (rms (player.renderOffline (0.2)) > 0.05f);
    player.unload();
    CHECK_FALSE (player.isLoaded());
    CHECK_FALSE (player.isPlaying());
    const auto out = player.renderOffline (0.2);
    // Only the limiter's look-ahead tail of the last block may remain.
    juce::AudioBuffer<float> rest (2, out.getNumSamples() - player.latencyFrames());
    for (int c = 0; c < 2; ++c)
        rest.copyFrom (c, 0, out, c, player.latencyFrames(), rest.getNumSamples());
    CHECK (rms (rest) == 0);
}

// MARK: - Limiter

namespace
{
juce::AudioBuffer<float> sineBuffer (int frames, const std::function<float (int)>& amplitude)
{
    juce::AudioBuffer<float> buffer (2, frames);
    for (int i = 0; i < frames; ++i)
    {
        const auto value = amplitude (i) * std::sin (twoPi * 440.0f * static_cast<float> (i) / static_cast<float> (rate));
        buffer.setSample (0, i, value);
        buffer.setSample (1, i, -0.5f * value);
    }
    return buffer;
}

juce::AudioBuffer<float> limited (const juce::AudioBuffer<float>& input, int block)
{
    Limiter limiter;
    limiter.prepare (rate, 2);
    auto output = input;
    for (int start = 0; start < output.getNumSamples(); start += block)
    {
        const auto n = std::min (block, output.getNumSamples() - start);
        std::array<float*, 2> channels { output.getWritePointer (0, start), output.getWritePointer (1, start) };
        limiter.process (channels.data(), 2, n);
    }
    return output;
}
} // namespace

TEST_CASE ("the limiter delays material below the ceiling bit for bit", "[audio][limiter]")
{
    Limiter limiter;
    limiter.prepare (rate, 2);
    const auto latency = limiter.latencyFrames();
    CHECK (latency == 88); // 2 ms
    const auto input = sineBuffer (20000, [] (int) { return 0.95f; });
    const auto output = limited (input, 333);
    for (int c = 0; c < 2; ++c)
    {
        for (int i = 0; i < latency; ++i)
            REQUIRE (output.getSample (c, i) == 0);
        for (int i = latency; i < output.getNumSamples(); ++i)
            REQUIRE (output.getSample (c, i) == input.getSample (c, i - latency));
    }
}

TEST_CASE ("the limiter keeps peaks at the ceiling and recovers to unity", "[audio][limiter]")
{
    // 0.3 s at 1.6 (above full scale), then 0.7 s at 0.5.
    const auto input = sineBuffer (44100, [] (int i) { return i < 13230 ? 1.6f : 0.5f; });
    const auto output = limited (input, 512);
    float peak = 0;
    for (int c = 0; c < 2; ++c)
        peak = std::max (peak, output.getMagnitude (c, 0, output.getNumSamples()));
    CHECK (peak <= Limiter::ceiling + 1e-6f);
    CHECK (peak > Limiter::ceiling - 0.01f);
    // Released well before the end: unity again (delayed copy of the input).
    const auto latency = 88;
    for (int i = 40000; i < 44100; ++i)
        REQUIRE (output.getSample (0, i) == input.getSample (0, i - latency));
    // The same output for any block size.
    const auto other = limited (input, 37);
    for (int i = 0; i < 44100; ++i)
        REQUIRE (other.getSample (1, i) == output.getSample (1, i));
}
