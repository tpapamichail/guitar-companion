// LoopRegion rules from PracticeTransportTests (invalid loops) and
// PracticeExperienceTests (dragging the handles).
#include <catch2/catch_test_macros.hpp>

#include "gc/domain/LoopRegion.h"

using gc::LoopRegion;

TEST_CASE ("LoopRegion: invalid loops are rejected", "[domain][loop]")
{
    CHECK_FALSE (LoopRegion::make (2, 1).has_value());
    CHECK_FALSE (LoopRegion::make (1, 1.1).has_value()); // shorter than minimum
    CHECK_FALSE (LoopRegion::make (-0.5, 1).has_value());
    CHECK (LoopRegion::make (1, 2)->duration() == 1);
    CHECK (LoopRegion::make (0, 0.25).has_value());
}

TEST_CASE ("LoopRegion: contains is half-open", "[domain][loop]")
{
    const auto loop = *LoopRegion::make (1, 2);
    CHECK (loop.contains (1));
    CHECK (loop.contains (1.999));
    CHECK_FALSE (loop.contains (2));
    CHECK_FALSE (loop.contains (0.999));
}

TEST_CASE ("PracticeExperience: dragging loop handles clamps to the song and keeps the opposite end", "[domain][loop]")
{
    const auto loop = *LoopRegion::make (10, 15);
    CHECK (loop.moving (LoopRegion::Edge::start, -1, 20) == LoopRegion::make (0, 15));
    CHECK (loop.moving (LoopRegion::Edge::end, 25, 20) == LoopRegion::make (10, 20));
    CHECK (loop.moving (LoopRegion::Edge::end, 1, 20)->duration() == LoopRegion::minimumDuration);
    CHECK (loop.moving (LoopRegion::Edge::start, 18, 20)->duration() == LoopRegion::minimumDuration);
}
