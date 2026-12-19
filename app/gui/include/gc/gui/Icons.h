#pragma once

#include <juce_graphics/juce_graphics.h>

namespace gc::gui
{
/** Line icons standing in for the SF Symbols the Swift app uses. */
enum class Icon
{
    musicNoteHouse,     ///< "music.note.house" (All Songs)
    star,               ///< "star"
    starFill,           ///< "star.fill"
    clock,              ///< "clock"
    chartBar,           ///< "chart.bar"
    person,             ///< "person"
    squareAndArrowDown, ///< "square.and.arrow.down" (Import Audio…)
    link,               ///< "link"
    sidebarLeft,        ///< "sidebar.left" (toggle the sidebar)
    arrowUpArrowDown,   ///< "arrow.up.arrow.down" (Sort)
    chevronDown,        ///< "chevron.down"
    magnifyingGlass,    ///< "magnifyingglass"
    stack3d,            ///< "square.stack.3d.up.fill" (stem count)
    musicNote,          ///< "music.note"
    guitars             ///< "guitars"
};

/** Draws `icon` fitted into `area` in the current colour. `lineWidth` is the
    stroke of outline icons in points (SF Symbols regular weight ≈ 1.3 at 16 pt). */
void drawIcon (juce::Graphics& g, Icon icon, juce::Rectangle<float> area, float lineWidth = 1.3f);
} // namespace gc::gui
