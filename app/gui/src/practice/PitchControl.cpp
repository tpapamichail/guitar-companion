#include "gc/gui/practice/PitchControl.h"

#include "gc/gui/practice/PracticeFormat.h"
#include "gc/support/Localization.h"

namespace gc::gui
{
namespace
{
const juce::Font bodyFont() { return juce::FontOptions (13.5f); }
const juce::Font captionFont() { return juce::FontOptions (11.0f); }
constexpr int stepperWidth = 2 * 26;
} // namespace

PitchControl::PitchControl (app::AppController& controller) : app (controller), reset ("pitchReset", {})
{
    setComponentID ("pitchControl");
    reset.setTint (accentColourId);
    reset.setFont (bodyFont());
    reset.onClick = [this] { app.setPitch (0); };
    addChildComponent (reset);

    down.setComponentID ("pitchDown");
    up.setComponentID ("pitchUp");
    down.setButtonText (juce::String::fromUTF8 ("−"));
    up.setButtonText ("+");
    down.setConnectedEdges (juce::Button::ConnectedOnRight);
    up.setConnectedEdges (juce::Button::ConnectedOnLeft);
    down.onClick = [this] { app.setPitch (juce::jmax (-12.0f, app.practice().pitchSemitones - 1.0f)); };
    up.onClick = [this] { app.setPitch (juce::jmin (12.0f, app.practice().pitchSemitones + 1.0f)); };
    addAndMakeVisible (down);
    addAndMakeVisible (up);
    refresh();
}

void PitchControl::refresh()
{
    const auto semitones = app.practice().pitchSemitones;
    value = practice::semitoneText (semitones);
    reset.setText (gc::tr ("Reset"));
    reset.setVisible (semitones != 0.0f);
    down.setEnabled (semitones > -12.0f);
    up.setEnabled (semitones < 12.0f);
    for (auto* button : { &down, &up })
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
    auto row = bounds.removeFromTop (22);
    row.removeFromLeft (practice::textWidth (captionFont(), gc::tr ("Semitones")) + 8);
    down.setBounds (row.removeFromLeft (stepperWidth / 2));
    up.setBounds (row.removeFromLeft (stepperWidth / 2));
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
    g.drawText (gc::tr ("Semitones"), bounds.removeFromTop (22), juce::Justification::centredLeft, false);
}
} // namespace gc::gui
