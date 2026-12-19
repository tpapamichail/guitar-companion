// Port of TakePlaybackTests (TakeTests.swift): recorded takes are song-length
// files played as lanes (ARCHITECTURE decision 22). The renderer/recorder/alignment
// suites are WP8's (tests/studio). New: a take follows the song through a loop and
// at reduced speed, a rejected take keeps the previous takes, take volumes change
// while playing, and takes go away with load().
#include <catch2/catch_test_macros.hpp>

#include "gc/analysis/CountIn.h"
#include "gc/audio/PlaybackEngine.h"
#include "support/AudioTestSupport.h"

#include <cmath>
#include <optional>

using gc::CountIn;
using gc::LoopRegion;
using gc::StemKind;
using gc::Uuid;
using gc::audio::PlaybackEngine;
using gc::audio::PlayerError;
using gc::test::TempDirectory;
using gc::test::writeTone;

namespace
{
constexpr double sr = 44100.0;

/** Seconds where the 5 ms RMS of channel 0 first exceeds `threshold`. */
std::optional<double> firstOnset (const juce::AudioBuffer<float>& b, float threshold = 0.05f)
{
    const auto win = static_cast<int> (0.005 * sr);
    for (int i = 0; i + win < b.getNumSamples(); i += win)
    {
        float sum = 0;
        for (int j = i; j < i + win; ++j)
            sum += b.getSample (0, j) * b.getSample (0, j);
        if (std::sqrt (sum / static_cast<float> (win)) > threshold)
            return i / sr;
    }
    return std::nullopt;
}

/** A silent 3 s drum stem and a take with a 50 ms 440 Hz burst at 1.0 s. */
juce::File loadPlayer (PlaybackEngine& player, const TempDirectory& dir)
{
    const auto stem = dir / "drums.wav";
    writeTone (stem, 3, sr, 2, [] (juce::int64, double) { return 0.0f; });
    const auto take = dir / "take.wav";
    writeTone (take, 3, sr, 1,
               [] (juce::int64 i, double rate)
               {
                   const auto inBurst = i >= static_cast<juce::int64> (1.0 * rate) && i < static_cast<juce::int64> (1.05 * rate);
                   return inBurst ? 0.5f * static_cast<float> (std::sin (2 * juce::MathConstants<double>::pi * 440 * static_cast<double> (i) / rate)) : 0.0f;
               });
    player.load ({ { StemKind::drums, stem } });
    return take;
}
} // namespace

TEST_CASE ("Takes: a take plays in time with the song", "[audio][takes]")
{
    TempDirectory dir;
    PlaybackEngine player;
    const auto take = loadPlayer (player, dir);
    player.setTakes ({ { Uuid::random(), take } });
    player.play();
    const auto onset = firstOnset (player.renderOffline (1.5));
    REQUIRE (onset.has_value());
    CHECK (std::abs (*onset - 1.0) < 0.06);
}

TEST_CASE ("Takes: a muted take is silent", "[audio][takes]")
{
    TempDirectory dir;
    PlaybackEngine player;
    const auto take = loadPlayer (player, dir);
    const auto id = Uuid::random();
    player.setTakes ({ { id, take } });
    player.setTakeVolumes ({ { id, 0.0f } });
    player.play();
    CHECK (! firstOnset (player.renderOffline (1.5)).has_value());
}

TEST_CASE ("Takes: a take of the wrong length is rejected", "[audio][takes]")
{
    TempDirectory dir;
    PlaybackEngine player;
    const auto take = loadPlayer (player, dir);
    const auto shortTake = dir / "short.wav";
    writeTone (shortTake, 1);
    CHECK_THROWS_AS (player.setTakes ({ { Uuid::random(), shortTake } }), PlayerError);
    // New: the previous takes stay.
    player.setTakes ({ { Uuid::random(), take } });
    CHECK_THROWS_AS (player.setTakes ({ { Uuid::random(), take }, { Uuid::random(), shortTake } }), PlayerError);
    player.play();
    CHECK (firstOnset (player.renderOffline (1.5)).has_value());
}

TEST_CASE ("Takes: clock time maps to song time", "[audio][takes]")
{
    TempDirectory dir;
    PlaybackEngine player;
    (void) loadPlayer (player, dir);
    CHECK (player.songTime (0) == std::nullopt);
    player.setRate (0.5f);
    player.setCountIn (CountIn (2, 120));
    player.play();
    (void) player.renderOffline (0.5);
    // Count-in lasts 1 s of song time = 2 s at half speed; song time is negative until then.
    const auto during = player.songTime (static_cast<juce::int64> (0.5 * sr));
    REQUIRE (during.has_value());
    CHECK (std::abs (*during - -0.75) < 0.01);
    const auto later = player.songTime (static_cast<juce::int64> (3 * sr));
    REQUIRE (later.has_value());
    CHECK (std::abs (*later - 0.5) < 0.01);
    player.pause();
    CHECK (player.songTime (0) == std::nullopt);
}

TEST_CASE ("Takes: the player reports looping", "[audio][takes]")
{
    TempDirectory dir;
    PlaybackEngine player;
    (void) loadPlayer (player, dir);
    CHECK (! player.isLooping());
    player.setLoop (LoopRegion::make (0.5, 1.5));
    player.play();
    CHECK (player.isLooping());
}

// MARK: - New

TEST_CASE ("Takes: a take follows the song through a loop and at reduced speed", "[audio][takes]")
{
    TempDirectory dir;
    PlaybackEngine player;
    const auto take = loadPlayer (player, dir);
    player.setTakes ({ { Uuid::random(), take } });
    player.setLoop (LoopRegion::make (0.9, 1.4));
    player.setRate (0.5f);
    player.play(); // starts at the loop start, 0.1 s of song before the burst
    const auto out = player.renderOffline (1.4);
    const auto onset = firstOnset (out);
    REQUIRE (onset.has_value());
    CHECK (std::abs (*onset - 0.2) < 0.02);
    // Second pass: 0.5 s of song later = 1.0 s of output.
    juce::AudioBuffer<float> rest (1, out.getNumSamples() - static_cast<int> (0.6 * sr));
    rest.copyFrom (0, 0, out, 0, static_cast<int> (0.6 * sr), rest.getNumSamples());
    const auto second = firstOnset (rest);
    REQUIRE (second.has_value());
    CHECK (std::abs (*second + 0.6 - 1.2) < 0.02);
}

TEST_CASE ("Takes: take volumes change while playing and load() removes the takes", "[audio][takes]")
{
    TempDirectory dir;
    PlaybackEngine player;
    const auto take = loadPlayer (player, dir);
    const auto id = Uuid::random();
    player.setTakes ({ { id, take } });
    player.setTakeVolumes ({ { id, 0.0f } });
    player.play();
    (void) player.renderOffline (0.5);
    player.setTakeVolumes ({});
    CHECK (firstOnset (player.renderOffline (1.0)).has_value());

    TempDirectory other; // the first files are still mapped by the engine
    (void) loadPlayer (player, other);
    player.play();
    CHECK (! firstOnset (player.renderOffline (1.5)).has_value());
}
