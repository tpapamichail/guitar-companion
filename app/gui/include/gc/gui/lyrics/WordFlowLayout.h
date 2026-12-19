#pragma once

#include <juce_graphics/juce_graphics.h>

#include <vector>

namespace gc::gui
{
/** Wraps a chord and its word together when the practice pane gets narrow
    (Swift `WordFlow` layout): items flow left to right and wrap to a new
    row when the next one would cross `width`. */
struct WordFlowLayout
{
    struct Result
    {
        /** Top-left corner of each item, relative to the layout's origin. */
        std::vector<juce::Point<float>> positions;
        /** Widest row and total height. */
        float width = 0;
        float height = 0;
    };

    /** @param sizes   width × height of each item.
        @param spacing horizontal gap between items and vertical gap between rows. */
    static Result arrange (const std::vector<juce::Point<float>>& sizes, float width, float spacing);
};
} // namespace gc::gui
