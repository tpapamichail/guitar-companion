#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::gui
{
/** Root component of the main window (empty until the UI work packages). */
class MainComponent final : public juce::Component
{
public:
    static constexpr int defaultWidth = 1100;
    static constexpr int defaultHeight = 720;

    MainComponent();

    void paint (juce::Graphics&) override;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
} // namespace gc::gui
