#pragma once

#include "gc/gui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::gui
{
/** Paints a component (and its children) into an image, headless: the
    component need not be on screen. Default 2× like a Retina snapshot. */
juce::Image renderSnapshot (juce::Component& component, float scale = 2.0f);

/** Writes the image as PNG, creating parent directories. */
bool writePng (const juce::Image& image, const juce::File& file);

/** Renders `<dir>/<name>-light.png` and `<dir>/<name>-dark.png`, then restores
    the theme's mode. Returns the files written (light first). */
juce::Array<juce::File> writeThemedSnapshots (juce::Component& component,
                                              ThemeController& theme,
                                              const juce::File& directory,
                                              const juce::String& name,
                                              float scale = 2.0f);
} // namespace gc::gui
