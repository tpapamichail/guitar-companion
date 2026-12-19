#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::gui
{
/** Compact mute/solo toggle with a clear on-state, sized for quick clicking
    (Swift `ChannelButton`): 34 × 30, filled with `onColour` when on. The owner
    sets the toggle state from the model; clicks only call `onClick`. */
class ChannelButton final : public juce::Button
{
public:
    static constexpr int width = 34;
    static constexpr int height = 30;

    ChannelButton (const juce::String& componentID, const juce::String& title, juce::Colour onColour);

    void paintButton (juce::Graphics&, bool isMouseOverButton, bool isButtonDown) override;

private:
    juce::Colour onColour;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChannelButton)
};
} // namespace gc::gui
