#include "gc/gui/practice/SpeedControl.h"

#include "gc/gui/Typography.h"
#include "gc/gui/practice/PracticeFormat.h"
#include "gc/support/Localization.h"

#include <cmath>

namespace gc::gui
{
namespace
{
constexpr int sliderWidth = 220;
juce::Font bodyFont() { return Typography::font (TextStyle::body); }
juce::Font captionFont() { return Typography::font (TextStyle::caption); }
} // namespace

SpeedControl::SpeedControl (app::AppController& controller) : app (controller), reset ("speedReset", {})
{
    setComponentID ("speedControl");
    reset.setTint (linkColourId); // .buttonStyle(.link)
    reset.setFont (bodyFont());
    reset.onClick = [this] { app.setRate (1); };
    addChildComponent (reset);

    slider.setComponentID ("speedSlider");
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRange (0.5, 1.5);
    slider.onValueChange = [this] {
        app.setRate (static_cast<float> (std::round (slider.getValue() * 20.0) / 20.0));
    };
    addAndMakeVisible (slider);
    refresh();
}

void SpeedControl::refresh()
{
    const auto rate = app.practice().rate;
    value = practice::speedText (rate);
    reset.setText (gc::tr ("Reset"));
    reset.setVisible (rate != 1.0f);
    slider.setTitle (gc::tr ("Playback speed"));
    slider.setValue (rate, juce::dontSendNotification);
    resized();
    repaint();
}

int SpeedControl::idealWidth() const { return sliderWidth; }

void SpeedControl::resized()
{
    auto bounds = getLocalBounds();
    auto header = bounds.removeFromTop (20);
    header.removeFromLeft (practice::textWidth (bodyFont(), gc::tr ("Speed")) + 8 + practice::textWidth (bodyFont(), value) + 8);
    reset.setBounds (header.removeFromLeft (reset.idealWidth()));
    bounds.removeFromTop (2);
    slider.setBounds (bounds.removeFromTop (22).withWidth (juce::jmin (sliderWidth, getWidth())));
}

void SpeedControl::paint (juce::Graphics& g)
{
    auto header = getLocalBounds().removeFromTop (20);
    const auto title = gc::tr ("Speed");
    g.setFont (bodyFont());
    g.setColour (Theme::colour (*this, secondaryTextColourId));
    g.drawText (title, header.removeFromLeft (practice::textWidth (bodyFont(), title)), juce::Justification::centredLeft, false);
    header.removeFromLeft (8);
    g.setColour (Theme::colour (*this, primaryTextColourId));
    g.drawText (value, header, juce::Justification::centredLeft, false);

    g.setFont (captionFont());
    g.setColour (Theme::colour (*this, secondaryTextColourId));
    g.drawText (gc::tr ("Pitch is preserved"), getLocalBounds().removeFromBottom (18), juce::Justification::centredLeft, true);
}
} // namespace gc::gui
