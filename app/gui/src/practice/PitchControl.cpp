#include "gc/gui/practice/PitchControl.h"

#include "gc/gui/Typography.h"
#include "gc/gui/practice/PracticeFormat.h"
#include "gc/support/Localization.h"

namespace gc::gui
{
namespace
{
juce::Font bodyFont() { return Typography::font (TextStyle::body); }
juce::Font captionFont() { return Typography::font (TextStyle::caption); }
constexpr int stepperWidth = practice::Stepper::preferredWidth;
} // namespace

PitchControl::PitchControl (app::AppController& controller) : app (controller), reset ("pitchReset", {})
{
    setComponentID ("pitchControl");
    reset.setTint (linkColourId); // .buttonStyle(.link)
    reset.setFont (bodyFont());
    reset.onClick = [this] { app.setPitch (0); };
    addChildComponent (reset);

    stepper.onStep = [this] (int delta) {
        app.setPitch (juce::jlimit (-12.0f, 12.0f, app.practice().pitchSemitones + static_cast<float> (delta)));
    };
    addAndMakeVisible (stepper);
    refresh();
}

void PitchControl::refresh()
{
    const auto semitones = app.practice().pitchSemitones;
    value = practice::semitoneText (semitones);
    reset.setText (gc::tr ("Reset"));
    reset.setVisible (semitones != 0.0f);
    stepper.downButton().setEnabled (semitones > -12.0f);
    stepper.upButton().setEnabled (semitones < 12.0f);
    for (auto* button : { &stepper.downButton(), &stepper.upButton() })
        button->setTitle (gc::tr ("Transpose in semitones"));
    resized();
    repaint();
}

int PitchControl::idealWidth() const
{
    const auto header = practice::textWidth (bodyFont(), gc::tr ("Transpose")) + 8 + practice::textWidth (bodyFont(), "+12") + 8
                        + reset.idealWidth();
    const auto stepper = practice::textWidth (captionFont(), gc::tr ("Semitones")) + 8 + stepperWidth;
    return juce::jmax (header, stepper);
}

void PitchControl::resized()
{
    auto bounds = getLocalBounds();
    auto header = bounds.removeFromTop (20);
    header.removeFromLeft (practice::textWidth (bodyFont(), gc::tr ("Transpose")) + 8 + practice::textWidth (bodyFont(), value) + 8);
    reset.setBounds (header.removeFromLeft (reset.idealWidth()));
    bounds.removeFromTop (4);
    auto row = bounds.removeFromTop (practice::Stepper::preferredHeight);
    row.removeFromLeft (practice::textWidth (captionFont(), gc::tr ("Semitones")) + 8);
    stepper.setBounds (row.removeFromLeft (stepperWidth));
}

void PitchControl::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds();
    auto header = bounds.removeFromTop (20);
    const auto title = gc::tr ("Transpose");
    g.setFont (bodyFont());
    g.setColour (Theme::colour (*this, secondaryTextColourId));
    g.drawText (title, header.removeFromLeft (practice::textWidth (bodyFont(), title)), juce::Justification::centredLeft, false);
    header.removeFromLeft (8);
    g.setColour (Theme::colour (*this, primaryTextColourId));
    g.drawText (value, header, juce::Justification::centredLeft, false);

    bounds.removeFromTop (4);
    g.setFont (captionFont());
    g.setColour (Theme::colour (*this, secondaryTextColourId));
    g.drawText (gc::tr ("Semitones"), bounds.removeFromTop (practice::Stepper::preferredHeight), juce::Justification::centredLeft, false);
}
} // namespace gc::gui
