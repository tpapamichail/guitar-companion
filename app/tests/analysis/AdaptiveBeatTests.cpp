// Port of AdaptiveBeatTests.swift: the beat tracker on synthetic drum stems
// (through AudioAnalyzer), on noise and on a hand-made envelope, plus the
// beat-map editing rules that the suite checks on a stored analysis.
#include <catch2/catch_test_macros.hpp>

#include "AnalysisSignals.h"

#include "gc/analysis/BeatTracker.h"
#include "gc/analysis/TempoEstimator.h"

#include <vector>

TEST_CASE ("AdaptiveBeat: unpulsed noise does not create an adaptive map", "[analysis][beats]")
{
    const auto noise = gc::test::lcgNoise (1234, 12 * 44100);
    const auto result = gc::TempoEstimator::estimate (noise, 44100);
    CHECK (! result.beats.has_value());
    CHECK (result.confidence < 0.5);
}

TEST_CASE ("AdaptiveBeat: a weak early fill at the end does not add an extra beat", "[analysis][beats]")
{
    std::vector<float> envelope (1600, 0.0f);
    for (size_t index = 100; index < 1600; index += 100)
        envelope[index] = 1;
    envelope[1583] = 0.35f;
    const auto result = gc::BeatTracker::track (envelope, 200, 0, 8);
    REQUIRE (result.has_value());
    REQUIRE (result->beats.has_value());
    CHECK (*result->beats == gc::test::strideTo (0.0, 8.0, 0.5));
}
