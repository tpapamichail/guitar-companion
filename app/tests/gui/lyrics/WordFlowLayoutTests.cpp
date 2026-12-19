// WordFlowLayout (Swift `WordFlow`) and locale-aware decimals.
#include <catch2/catch_test_macros.hpp>

#include "gc/gui/lyrics/LocalizedNumber.h"
#include "gc/gui/lyrics/WordFlowLayout.h"

#include <limits>

using gc::gui::WordFlowLayout;

TEST_CASE ("Word flow wraps an item that would cross the width", "[gui][lyrics]")
{
    const auto r = WordFlowLayout::arrange ({ { 30, 10 }, { 40, 12 }, { 50, 10 } }, 80, 5);
    REQUIRE (r.positions.size() == 3);
    CHECK (r.positions[0] == juce::Point<float> (0, 0));
    CHECK (r.positions[1] == juce::Point<float> (35, 0));
    CHECK (r.positions[2] == juce::Point<float> (0, 17)); // row height 12 + spacing 5
    CHECK (r.width == 75);
    CHECK (r.height == 27);
}

TEST_CASE ("Word flow keeps an oversized first item on its row and fits all in an unbounded width", "[gui][lyrics]")
{
    const auto narrow = WordFlowLayout::arrange ({ { 100, 10 }, { 10, 10 } }, 50, 4);
    CHECK (narrow.positions[0] == juce::Point<float> (0, 0));
    CHECK (narrow.positions[1] == juce::Point<float> (0, 14));
    CHECK (narrow.width == 100);

    const auto wide = WordFlowLayout::arrange ({ { 10, 8 }, { 20, 9 }, { 30, 7 } },
                                               std::numeric_limits<float>::infinity(), 2);
    CHECK (wide.positions[2] == juce::Point<float> (34, 0));
    CHECK (wide.width == 64);
    CHECK (wide.height == 9);

    const auto empty = WordFlowLayout::arrange ({}, 100, 3);
    CHECK (empty.positions.empty());
    CHECK (empty.width == 0);
    CHECK (empty.height == 0);
}

TEST_CASE ("Decimals use the separator of the app language", "[gui][lyrics]")
{
    CHECK (gc::gui::localizedDecimal (0.25, 2, "el") == "0,25");
    CHECK (gc::gui::localizedDecimal (0.25, 2, "en") == "0.25");
    CHECK (gc::gui::localizedDecimal (1.3, 1, "en") == "1.3");
    CHECK (gc::gui::localizedDecimal (5, 0, "el") == "5");
    CHECK (gc::gui::localizedDecimal (12.0, 1, "el") == "12,0");
}
