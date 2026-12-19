// New in the JUCE port: decision 22's alignment formula as a pure function
// (the Swift app computes it inline in StudioModel.stopRecording with host time).
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "gc/studio/TakeAlignment.h"

using Catch::Matchers::WithinAbs;
using gc::studio::TakeAlignment;

TEST_CASE ("TakeAlignment: without latency the capture clock maps straight to song time", "[studio][takes]")
{
    TakeAlignment alignment;
    alignment.sampleRate = 48000;
    alignment.startSample = 96000;
    alignment.songTimeAtStart = 10;
    CHECK_THAT (alignment.songStart (96000), WithinAbs (10.0, 1e-12));
    CHECK_THAT (alignment.songStart (96000 + 48000), WithinAbs (11.0, 1e-12));
    CHECK_THAT (alignment.songStart (96000 - 24000), WithinAbs (9.5, 1e-12));
}

TEST_CASE ("TakeAlignment: practice speed scales elapsed capture time", "[studio][takes]")
{
    TakeAlignment alignment;
    alignment.sampleRate = 44100;
    alignment.startSample = 0;
    alignment.songTimeAtStart = -0.5; // count-in
    alignment.rate = 0.75;
    CHECK_THAT (alignment.songStart (88200), WithinAbs (-0.5 + 2 * 0.75, 1e-12));
}

TEST_CASE ("TakeAlignment: latencies and the user correction move the take earlier", "[studio][takes]")
{
    TakeAlignment alignment;
    alignment.sampleRate = 48000;
    alignment.startSample = 1000;
    alignment.songTimeAtStart = 2;
    alignment.rate = 0.5;
    alignment.inputLatencySamples = 240;  // 5 ms
    alignment.outputLatencySamples = 480; // 10 ms
    alignment.userCorrectionSeconds = 0.012;
    // 2 + (49000 − 240 − 480 − 576 − 1000) / 48000 × 0.5
    const double expected = 2 + (49000.0 - 240 - 480 - 0.012 * 48000 - 1000) / 48000 * 0.5;
    CHECK_THAT (alignment.songStart (49000), WithinAbs (expected, 1e-12));
    CHECK (alignment.songStart (49000) < 2 + 1.0 * 0.5);
}
