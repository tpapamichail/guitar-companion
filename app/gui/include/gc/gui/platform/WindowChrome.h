#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <vector>

namespace gc::gui::platform
{
/** Whether this OS draws the toolbar into a unified, transparent title bar
    (macOS). Windows and Linux keep their native title bar. */
bool supportsUnifiedTitleBar();

/** macOS: makes `window` (a top-level window on the desktop) a unified-title-bar
    window like the Swift app's: full-size content view, transparent title bar,
    hidden title, the traffic lights centred vertically in a toolbar band of
    `toolbarHeight` points (kept there across resizes). Returns false where
    unsupported or when the window has no native peer yet. */
bool applyUnifiedTitleBar (juce::Component& window, int toolbarHeight);

/** Whether `window` currently has the unified title bar. */
bool hasUnifiedTitleBar (juce::Component& window);

/** The close, minimise and zoom buttons in window coordinates (empty when none). */
std::vector<juce::Rectangle<float>> trafficLightFrames (juce::Component& window);

/** Where content in the toolbar band may start so it clears the traffic
    lights (0 without a unified title bar or in full screen). */
int trafficLightsTrailingEdge (juce::Component& window);

/** Whether a click at `point` (window coordinates) goes to the JUCE view. */
bool juceViewReceivesClickAt (juce::Component& window, juce::Point<int> point);

/** Moves the window with the mouse from the current mouse-down (macOS: the
    native window drag, with snapping); false where unsupported. */
bool beginWindowDrag (juce::Component& anyComponentInWindow);

/** The system's title-bar double-click action (zoom or minimise). */
void titleBarDoubleClicked (juce::Component& anyComponentInWindow);
} // namespace gc::gui::platform
