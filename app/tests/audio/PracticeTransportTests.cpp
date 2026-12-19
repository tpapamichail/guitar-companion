// Port of the loop and alignment tests of PracticeTransportTests.swift
// (`loopWrapsPlaybackBetweenAAndB`, `stemsStayAlignedAcrossLoopBoundaries`,
// `playingFromOutsideTheLoopJumpsToItsStart`, `clearingTheLoopContinuesToTheEnd`,
// `loopBoundaryIsCrossfadedWithoutAClick`). The speed/pitch tests belong to WP5b
// (PracticeTransportRateTests.cpp); `invalidLoopsAreRejected` is already ported in
// tests/domain/LoopRegionTests.cpp. New: loop passes are sample-exact, loop edits
// while playing, isLooping, crossfade length and loop bounds.
#include <catch2/catch_test_macros.hpp>

#include "gc/audio/LoopCrossfade.h"
#include "gc/audio/PlaybackEngine.h"
#include "support/AudioTestSupport.h"

#include <cmath>
#include <vector>

using gc::LoopRegion;
using gc::StemKind;
using gc::audio::LoopBounds;
using gc::audio::PlaybackEngine;
using gc::test::TempDirectory;
using gc::test::writeTone;

namespace
{
constexpr double rate = 44100.0;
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

float envelopeTone (juce::int64 i, double sr)
{
    const auto t = static_cast<float> (i) / static_cast<float> (sr);
    return 0.3f * std::sin (twoPi * 220 * t) * (0.5f + 0.5f * std::sin (twoPi * 1.3f * t));
}

void loadCancelling (PlaybackEngine& player, const TempDirectory& dir, double seconds = 4)
{
    const auto a = dir / "vocals.wav", b = dir / "instrumental.wav";
    writeTone (a, seconds, rate, 2, envelopeTone);
    writeTone (b, seconds, rate, 2, [] (juce::int64 i, double sr) { return -envelopeTone (i, sr); });
    player.load ({ { StemKind::vocals, a }, { StemKind::instrumental, b } });
}

LoopRegion loop (double start, double end) { return *LoopRegion::make (start, end); }
} // namespace

TEST_CASE ("loop wraps playback between A and B", "[audio][transport]")
{
    TempDirectory dir;
    PlaybackEngine player;
    loadCancelling (player, dir);
    player.setLoop (loop (1.0, 1.5));
    player.seek (1.0);
    player.play();
    (void) player.renderOffline (0.8); // 1.0 → 1.5 → wrap → 1.3
    CHECK (std::abs (player.currentTime() - 1.3) < 0.02);
    (void) player.renderOffline (1.0); // two more passes: 1.3 → … → 1.3
    CHECK (std::abs (player.currentTime() - 1.3) < 0.02);
    CHECK (player.isPlaying());
}

TEST_CASE ("stems stay aligned across loop boundaries", "[audio][transport]")
{
    TempDirectory dir;
    PlaybackEngine player;
    loadCancelling (player, dir);
    player.setLoop (loop (0.5, 0.8));
    player.play();
    const auto out = player.renderOffline (2);
    CHECK (out.getNumSamples() == 88200);
    CHECK (rms (out) < 1e-4f);
    CHECK (player.isLooping());
}

TEST_CASE ("playing from outside the loop jumps to its start", "[audio][transport]")
{
    TempDirectory dir;
    PlaybackEngine player;
    loadCancelling (player, dir);
    player.setLoop (loop (2.0, 3.0));
    player.seek (0.2);
    player.play();
    (void) player.renderOffline (0.25);
    CHECK (std::abs (player.currentTime() - 2.25) < 0.02);
}

TEST_CASE ("clearing the loop continues to the end", "[audio][transport]")
{
    TempDirectory dir;
    PlaybackEngine player;
    loadCancelling (player, dir);
    player.setLoop (loop (0.5, 1.0));
    player.seek (0.5);
    player.play();
    (void) player.renderOffline (0.25);
    player.setLoop (std::nullopt);
    (void) player.renderOffline (1.0);
    CHECK (std::abs (player.currentTime() - 1.75) < 0.02);
    CHECK_FALSE (player.isLooping());
}

TEST_CASE ("loop boundary is crossfaded without a click", "[audio][transport]")
{
    TempDirectory dir;
    const auto a = dir / "bass.wav";
    // 50 Hz sine: at 1.505 s it peaks (0.5) while 1.0 s is a zero crossing,
    // so a hard cut at the loop boundary jumps by 0.5 in one sample.
    writeTone (a, 4, rate, 2,
               [] (juce::int64 i, double sr) { return 0.5f * std::sin (twoPi * 50 * static_cast<float> (i) / static_cast<float> (sr)); });
    PlaybackEngine player;
    player.load ({ { StemKind::bass, a } });
    player.setLoop (loop (1.0, 1.505));
    player.seek (1.0);
    player.play();
    const auto out = player.renderOffline (2.2); // four wraps
    float maxStep = 0;
    for (int i = 2000; i < out.getNumSamples(); ++i)
        maxStep = std::max (maxStep, std::abs (out.getSample (0, i) - out.getSample (0, i - 1)));
    INFO ("largest sample step " << maxStep);
    CHECK (maxStep < 0.05f);
    CHECK (maxStep > 0.001f); // it did play
}

// MARK: - New in the port

TEST_CASE ("every loop pass is the crossfaded source, sample for sample", "[audio][transport]")
{
    // A non-periodic signal: any frame offset on any pass would show.
    const auto source = [] (juce::int64 i, double)
    { return 0.4f * std::sin (0.013f * static_cast<float> (i) + 0.00001f * static_cast<float> (i * i % 100003)); };
    TempDirectory dir;
    const auto file = dir / "guitar.wav";
    writeTone (file, 3, rate, 2, source);
    PlaybackEngine player;
    player.load ({ { StemKind::guitar, file } });
    player.setLoop (loop (1.0, 1.3)); // frames 44100…57330
    player.seek (1.2);
    player.play();
    const auto out = player.renderOffline (4.0); // about 13 passes

    const juce::int64 start = 44100, end = 57330;
    const auto n = static_cast<juce::int64> (0.015 * rate); // 661
    REQUIRE (gc::audio::loopCrossfade::length ({ start, end }, rate) == n);
    const auto expected = [&] (juce::int64 frame) -> float
    {
        if (frame < end - n)
            return source (frame, rate);
        const auto i = frame - (end - n);
        const auto phase = juce::MathConstants<float>::halfPi * (static_cast<float> (i) + 0.5f) / static_cast<float> (n);
        return source (frame, rate) * std::cos (phase) + source (start - n + i, rate) * std::sin (phase);
    };
    const auto latency = player.latencyFrames();
    juce::int64 frame = static_cast<juce::int64> (std::llround (1.2 * rate));
    float worst = 0;
    int passes = 0;
    for (int k = 0; k + latency < out.getNumSamples(); ++k)
    {
        worst = std::max (worst, std::abs (out.getSample (1, k + latency) - expected (frame)));
        if (++frame == end)
        {
            frame = start;
            ++passes;
        }
    }
    INFO ("largest deviation " << worst);
    CHECK (worst < 1e-6f);
    CHECK (passes >= 12);
}

TEST_CASE ("changing the loop while playing inside it keeps position and alignment", "[audio][transport]")
{
    TempDirectory dir;
    PlaybackEngine player;
    loadCancelling (player, dir);
    player.setLoop (loop (0.5, 1.5));
    player.seek (0.5);
    player.play();
    (void) player.renderOffline (0.3);
    const auto before = player.currentTime();
    player.setLoop (loop (0.4, 1.2)); // still inside
    CHECK (std::abs (player.currentTime() - before) < 0.001);
    CHECK (rms (player.renderOffline (1.5)) < 1e-4f);
    CHECK (player.currentTime() >= 0.4);
    CHECK (player.currentTime() < 1.2);
    // Moving the loop away from the playhead jumps to its new start.
    player.setLoop (loop (3.0, 3.5));
    CHECK (std::abs (player.currentTime() - 3.0) < 0.001);
    (void) player.renderOffline (0.1);
    CHECK (std::abs (player.currentTime() - 3.1) < 0.01);
}

TEST_CASE ("isLooping needs a loop and playback", "[audio][transport]")
{
    TempDirectory dir;
    PlaybackEngine player;
    loadCancelling (player, dir);
    player.setLoop (loop (1, 2));
    CHECK (player.loop() == loop (1, 2));
    CHECK_FALSE (player.isLooping());
    player.play();
    CHECK (player.isLooping());
    CHECK (std::abs (player.currentTime() - 1) < 0.001);
    player.pause();
    CHECK_FALSE (player.isLooping());
    // A stopped engine keeps its position when the loop changes.
    player.seek (0.2);
    player.setLoop (loop (2, 3));
    CHECK (std::abs (player.currentTime() - 0.2) < 0.001);
}

TEST_CASE ("loop bounds and crossfade length", "[audio][transport]")
{
    using gc::audio::loopCrossfade::length;
    const auto bounds = LoopBounds::make (loop (1.0, 1.505), rate, 176400);
    REQUIRE (bounds.has_value());
    CHECK (bounds->start == 44100);
    CHECK (bounds->end == 66371); // 1.505 · 44100 = 66370.5, rounded
    CHECK (LoopBounds::make (loop (3.9, 5), rate, 176400)->end == 176400); // clamped to the song
    CHECK_FALSE (LoopBounds::make (loop (5, 6), rate, 176400).has_value()); // past the end
    CHECK (length ({ 44100, 66371 }, rate) == 661);
    CHECK (length ({ 100, 30000 }, rate) == 100); // limited by the frames before A
    CHECK (length ({ 0, 30000 }, rate) == 0); // nothing before A: no crossfade
    CHECK (length ({ 44100, 46100 }, rate) == 500); // a quarter of the loop
}
