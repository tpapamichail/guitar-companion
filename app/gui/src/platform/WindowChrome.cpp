#include "gc/gui/platform/WindowChrome.h"

namespace gc::gui::platform
{
#if ! JUCE_MAC
// Windows and Linux keep the native title bar; the toolbar row is drawn below it.
bool supportsUnifiedTitleBar() { return false; }
bool applyUnifiedTitleBar (juce::Component&, int) { return false; }
bool hasUnifiedTitleBar (juce::Component&) { return false; }
std::vector<juce::Rectangle<float>> trafficLightFrames (juce::Component&) { return {}; }
int trafficLightsTrailingEdge (juce::Component&) { return 0; }

bool juceViewReceivesClickAt (juce::Component& window, juce::Point<int> point)
{
    return window.getLocalBounds().contains (point);
}

bool beginWindowDrag (juce::Component&) { return false; }
void titleBarDoubleClicked (juce::Component&) {}
#endif
} // namespace gc::gui::platform
