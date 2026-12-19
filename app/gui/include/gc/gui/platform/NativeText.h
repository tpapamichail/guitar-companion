#pragma once

#include <juce_core/juce_core.h>

#include <optional>

namespace gc::gui::platform
{
/** Width of `text` in the macOS system font as AppKit lays it out
    (`NSFont systemFontOfSize:weight:`, including SF's size-specific tracking).
    `weight`: 0 regular, 1 medium, 2 semibold, 3 bold. Empty on other OSes. */
std::optional<float> nativeSystemFontWidth (const juce::String& text, float points, int weight);
} // namespace gc::gui::platform
