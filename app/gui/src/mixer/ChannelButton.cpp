#include "gc/gui/mixer/ChannelButton.h"

#include "gc/gui/Theme.h"
#include "gc/gui/Typography.h"

namespace gc::gui
{
ChannelButton::ChannelButton (const juce::String& componentID, const juce::String& title, juce::Colour colour)
    : juce::Button (componentID), onColour (colour)
{
    setComponentID (componentID);
    setButtonText (title);
}

void ChannelButton::paintButton (juce::Graphics& g, bool isMouseOverButton, bool isButtonDown)
{
    const auto on = getToggleState();
    const auto secondary = Theme::colour (*this, secondaryTextColourId);
    const auto box = getLocalBounds().toFloat().withSizeKeepingCentre (static_cast<float> (width), static_cast<float> (height));
    auto fill = on ? onColour : secondary.withMultipliedAlpha (0.15f);
    if (isButtonDown)
        fill = fill.darker (0.15f);
    else if (isMouseOverButton)
        fill = fill.brighter (0.08f);
    g.setColour (fill);
    g.fillRoundedRectangle (box, 5.0f);
    if (! on)
    {
        g.setColour (secondary.withMultipliedAlpha (0.3f));
        g.drawRoundedRectangle (box.reduced (0.5f), 5.0f, 1.0f);
    }
    g.setColour (on ? juce::Colours::black : secondary);
    g.setFont (Typography::font (14.0f, FontWeight::bold));
    g.drawText (getButtonText(), box, juce::Justification::centred, false);
}
} // namespace gc::gui
