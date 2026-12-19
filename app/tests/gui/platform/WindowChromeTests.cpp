// The unified title bar (macOS): full-size content under a transparent title
// bar, traffic lights centred in the toolbar band, clicks reaching JUCE.
#include <catch2/catch_test_macros.hpp>

#include "gc/gui/platform/WindowChrome.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace platform = gc::gui::platform;

namespace
{
struct TestWindow final : juce::DocumentWindow
{
    TestWindow() : DocumentWindow ("Chrome", juce::Colours::white, allButtons)
    {
        setUsingNativeTitleBar (true);
        setResizable (true, false);
        setSize (900, 600);
        setTopLeftPosition (80, 80);
        setVisible (true);
    }
    void closeButtonPressed() override {}
};
} // namespace

TEST_CASE ("The unified title bar is offered on macOS only", "[gui][platform][chrome]")
{
#if JUCE_MAC
    CHECK (platform::supportsUnifiedTitleBar());
#else
    CHECK_FALSE (platform::supportsUnifiedTitleBar());
#endif
}

TEST_CASE ("A window gets full-size content under a transparent title bar", "[gui][platform][chrome]")
{
    TestWindow window;
    const auto applied = platform::applyUnifiedTitleBar (window, 52);
#if JUCE_MAC
    REQUIRE (applied);
    CHECK (platform::hasUnifiedTitleBar (window));
    // JUCE sees no native frame: the content starts at the window's top edge.
    auto* peer = window.getPeer();
    REQUIRE (peer != nullptr);
    CHECK (peer->getFrameSize().getTop() == 0);
    CHECK (peer->getFrameSize().getLeft() == 0);

    // Traffic lights: centred in the 52 pt toolbar band, the first one 25 pt
    // from the left edge, 20 pt apart (as in the Swift app's NavigationSplitView).
    const auto lights = platform::trafficLightFrames (window);
    REQUIRE (lights.size() == 3);
    CHECK (std::abs (lights[0].getCentreY() - 26.0f) <= 1.0f);
    CHECK (std::abs (lights[0].getCentreX() - 25.0f) <= 1.0f);
    CHECK (std::abs (lights[1].getCentreX() - lights[0].getCentreX() - 20.0f) <= 1.0f);
    CHECK (platform::trafficLightsTrailingEdge (window) >= 70);

    // Clicks in the toolbar band away from the lights reach the JUCE view (the
    // toolbar's buttons and the window drag are JUCE's), the lights stay native.
    CHECK (platform::juceViewReceivesClickAt (window, { 400, 20 }));
    CHECK (platform::juceViewReceivesClickAt (window, { 150, 40 }));
    CHECK_FALSE (platform::juceViewReceivesClickAt (window, lights[0].getCentre().roundToInt()));

    // The lights stay in place after a resize.
    window.setSize (1000, 650);
    const auto moved = platform::trafficLightFrames (window);
    REQUIRE (moved.size() == 3);
    CHECK (std::abs (moved[0].getCentreY() - 26.0f) <= 1.0f);
#else
    CHECK_FALSE (applied);
    CHECK_FALSE (platform::hasUnifiedTitleBar (window));
    CHECK (platform::trafficLightsTrailingEdge (window) == 0);
#endif
}
