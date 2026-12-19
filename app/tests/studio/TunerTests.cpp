// Port of TunerTests.swift (PitchDetectorTests, TunerNoteTests, TunerStreamTests),
// plus the ROADMAP claims: ±1 cent on synthetic strings, A4 430–450 Hz.
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "gc/studio/PitchDetector.h"

#include <cmath>
#include <cstdint>
#include <vector>

using gc::studio::PitchDetector;
using gc::studio::TunerReading;
using gc::studio::TunerStream;

namespace
{
constexpr double sr = 48000.0;
constexpr double pi = 3.14159265358979323846;

/** Plucked-string-like tone: weak fundamental, strong harmonics, decaying. */
std::vector<float> string (double f, double seconds = 0.2, double fundamental = 0.3)
{
    const double amplitudes[] = { fundamental, 1.0, 0.6, 0.4, 0.25 };
    std::vector<float> out (static_cast<size_t> (seconds * sr));
    for (size_t i = 0; i < out.size(); ++i)
    {
        const auto t = static_cast<double> (i) / sr;
        double sum = 0;
        for (int h = 0; h < 5; ++h)
            sum += amplitudes[h] * std::sin (2 * pi * f * (h + 1) * t);
        out[i] = static_cast<float> (0.3 * sum * std::exp (-t * 2));
    }
    return out;
}

std::vector<float> sine (double f, int count, int start = 0, float amplitude = 0.4f)
{
    std::vector<float> out (static_cast<size_t> (count));
    for (int i = 0; i < count; ++i)
        out[static_cast<size_t> (i)] = amplitude * static_cast<float> (std::sin (2 * pi * f * (start + i) / 48000.0));
    return out;
}

double centsBetween (double a, double b)
{
    return 1200 * std::log2 (a / b);
}
} // namespace

TEST_CASE ("PitchDetector: detects guitar string pitches", "[studio][tuner]")
{
    const auto frequency = GENERATE (82.41, 110.0, 146.83, 196.0, 246.94, 329.63, 659.26);
    CAPTURE (frequency);
    const auto x = string (frequency);
    const auto pitch = PitchDetector::detect (x.data(), static_cast<int> (x.size()), sr);
    REQUIRE (pitch.has_value());
    CAPTURE (pitch->frequency);
    CHECK (std::abs (pitch->frequency - frequency) / frequency < 0.002);
    CHECK (pitch->clarity > 0.8);
    // ROADMAP Phase 4: ±1 cent on synthetic strings.
    CHECK (std::abs (centsBetween (pitch->frequency, frequency)) < 1.0);
}

TEST_CASE ("PitchDetector: silence and noise have no pitch", "[studio][tuner]")
{
    const std::vector<float> silence (9600, 0.0f);
    CHECK_FALSE (PitchDetector::detect (silence.data(), static_cast<int> (silence.size()), sr).has_value());
    std::uint64_t seed = 42;
    std::vector<float> noise (9600);
    for (auto& value : noise)
    {
        seed = seed * 6364136223846793005ULL + 1442695040888963407ULL;
        value = static_cast<float> (static_cast<std::int64_t> (seed >> 11) % 1000) / 4000.0f;
    }
    CHECK_FALSE (PitchDetector::detect (noise.data(), static_cast<int> (noise.size()), sr).has_value());
}

TEST_CASE ("PitchDetector: too short a window has no pitch", "[studio][tuner]")
{
    const auto x = sine (110, 1000);
    CHECK_FALSE (PitchDetector::detect (x.data(), static_cast<int> (x.size()), sr).has_value());
}

TEST_CASE ("TunerReading: nearest note and cents", "[studio][tuner]")
{
    const TunerReading e (82.41, 440);
    CHECK (e.noteName() == "E");
    CHECK (e.octave() == 2);
    CHECK (std::abs (e.cents) < 1);
    const TunerReading sharpA (110 * std::pow (2.0, 10.0 / 1200), 440);
    CHECK (sharpA.noteName() == "A");
    CHECK (sharpA.octave() == 2);
    CHECK (std::abs (sharpA.cents - 10) < 0.1);
    const TunerReading flatG (196 * std::pow (2.0, -20.0 / 1200), 440);
    CHECK (flatG.noteName() == "G");
    CHECK (std::abs (flatG.cents + 20) < 0.1);
}

TEST_CASE ("TunerReading: reference pitch shifts the scale", "[studio][tuner]")
{
    const TunerReading reading (432, 432);
    CHECK (reading.noteName() == "A");
    CHECK (reading.octave() == 4);
    CHECK (std::abs (reading.cents) < 0.01);
    // The app offers A4 = 430…450 Hz.
    for (const double reference : { TunerReading::minReference, TunerReading::maxReference })
    {
        const TunerReading a (reference, reference);
        CHECK (a.midiNote == 69);
        CHECK (std::abs (a.cents) < 0.01);
    }
    CHECK (TunerReading::clampReference (420) == 430);
    CHECK (TunerReading::clampReference (460) == 450);
    CHECK (TunerReading::clampReference (441) == 441);
}

TEST_CASE ("TunerReading: standard tuning string finder", "[studio][tuner]")
{
    CHECK (TunerReading (83, 440).nearestStandardString() == 6);
    CHECK (TunerReading (330, 440).nearestStandardString() == 1);
}

TEST_CASE ("TunerStream: emits a reading every hop once the window is full", "[studio][tuner]")
{
    TunerStream stream (48000, 4096, 2048);
    const auto first = sine (110, 3000);
    CHECK (stream.feed (first.data(), static_cast<int> (first.size())).empty());
    const auto second = sine (110, 5200, 3000);
    const auto updates = stream.feed (second.data(), static_cast<int> (second.size()));
    REQUIRE (updates.size() == 3); // at 4096, 6144 and 8192 samples
    const auto& last = updates.back();
    REQUIRE (last.pitch.has_value());
    CHECK (std::abs (last.pitch->frequency - 110) < 0.3);
    CHECK (std::abs (last.peak - 0.4f) < 0.01f);
}

TEST_CASE ("TunerStream: reports clipping and silence", "[studio][tuner]")
{
    TunerStream stream (48000, 2048, 2048);
    const auto loudInput = sine (220, 2048, 0, 1.2f);
    const auto loud = stream.feed (loudInput.data(), 2048);
    REQUIRE_FALSE (loud.empty());
    CHECK (loud.back().isClipping());
    const std::vector<float> silence (2048, 0.0f);
    const auto quiet = stream.feed (silence.data(), 2048);
    REQUIRE_FALSE (quiet.empty());
    CHECK_FALSE (quiet.back().pitch.has_value());
    CHECK_FALSE (quiet.back().isClipping());
}
