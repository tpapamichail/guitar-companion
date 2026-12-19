#include "gc/gui/studio/TunerView.h"
#include "gc/gui/Typography.h"

#include "gc/gui/Theme.h"
#include "gc/gui/studio/StudioFormat.h"

#include <cmath>

namespace gc::gui
{
namespace
{
constexpr int readingHeight = 72, gaugeHeight = 22, captionHeight = 16, hintHeight = 76, referenceHeight = 26, gap = 8;

/** SF Symbol "tuningfork" stand-in: two prongs joined at the base and a handle
    ending in a ball, tilted 45 degrees with the prongs to the upper right. */
juce::Path tuningFork (juce::Rectangle<float> area)
{
    juce::Path fork;
    fork.addRoundedRectangle (0.0f, 0.0f, 1.0f, 6.0f, 0.5f);
    fork.addRoundedRectangle (3.0f, 0.0f, 1.0f, 6.0f, 0.5f);
    juce::Path base;
    base.addCentredArc (2.0f, 6.0f, 2.0f, 1.6f, 0.0f, juce::MathConstants<float>::halfPi,
                        juce::MathConstants<float>::halfPi * 3, true);
    juce::PathStrokeType (1.0f).createStrokedPath (base, base);
    fork.addPath (base);
    fork.addRoundedRectangle (1.5f, 7.2f, 1.0f, 4.8f, 0.5f);
    fork.addEllipse (1.2f, 11.4f, 1.6f, 1.6f);
    fork.applyTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::pi / 4, 2.0f, 6.5f));
    fork.applyTransform (fork.getTransformToScaleToFit (area, true));
    return fork;
}
} // namespace

TunerView::TunerView (app::StudioController& controller) : studio (controller)
{
    setComponentID ("tuner");
    note.setComponentID ("note");
    octave.setComponentID ("octave");
    centsLabel.setComponentID ("cents");
    frequencyLabel.setComponentID ("frequency");
    stringLabel.setComponentID ("string");
    message.setComponentID ("tunerMessage");
    referenceLabel.setComponentID ("reference");

    note.setFont (Typography::font (60.0f, FontWeight::semibold));
    note.setJustificationType (juce::Justification::centredRight);
    octave.setFont (Typography::font (TextStyle::title3));
    octave.setJustificationType (juce::Justification::bottomLeft);
    for (auto* l : { &centsLabel, &frequencyLabel, &stringLabel, &referenceLabel })
        l->setFont (Typography::font (TextStyle::caption));
    centsLabel.setJustificationType (juce::Justification::centredLeft);
    frequencyLabel.setJustificationType (juce::Justification::centred);
    stringLabel.setJustificationType (juce::Justification::centredRight);
    referenceLabel.setJustificationType (juce::Justification::centredRight);
    referenceLabel.setBorderSize ({});
    message.setFont (Typography::font (TextStyle::body));
    message.setJustificationType (juce::Justification::centredTop);
    for (auto* l : { &note, &octave, &centsLabel, &frequencyLabel, &stringLabel, &message, &referenceLabel })
    {
        l->setInterceptsMouseClicks (false, false);
        l->setBorderSize ({});
        addChildComponent (*l);
    }
    addChildComponent (gauge);
    referenceLabel.setVisible (true);

    referenceStepper.onStep = [this] (int step) { studio.setReference (studio.reference() + step); };
    addAndMakeVisible (referenceStepper);

    studio.addListener (this);
    gc::Localization::shared().addListener (this);
    lookAndFeelChanged();
    refresh();
}

TunerView::~TunerView()
{
    gc::Localization::shared().removeListener (this);
    studio.removeListener (this);
}

void TunerView::studioChanged() { refresh(); }
void TunerView::languageChanged() { refresh(); }

void TunerView::lookAndFeelChanged()
{
    const auto secondary = Theme::colour (*this, secondaryTextColourId);
    for (auto* l : { &octave, &centsLabel, &frequencyLabel, &stringLabel })
        l->setColour (juce::Label::textColourId, secondary);
    message.setColour (juce::Label::textColourId, Theme::colour (*this, primaryTextColourId));
    referenceLabel.setColour (juce::Label::textColourId, Theme::colour (*this, primaryTextColourId));
    refresh();
}

void TunerView::refresh()
{
    const auto& reading = studio.tuning();
    const bool had = hasReading;
    hasReading = reading.has_value();
    if (reading)
    {
        const bool inTune = std::abs (reading->cents) < 5;
        note.setText (juce::String::fromUTF8 (reading->noteName().c_str()), juce::dontSendNotification);
        note.setColour (juce::Label::textColourId,
                        Theme::colour (*this, inTune ? inkColourId : primaryTextColourId));
        octave.setText (juce::String (reading->octave()), juce::dontSendNotification);
        gauge.setCents (reading->cents);
        centsLabel.setText (StudioFormat::cents (reading->cents), juce::dontSendNotification);
        frequencyLabel.setText (StudioFormat::hertz (reading->frequency), juce::dontSendNotification);
        stringLabel.setText (gc::tr ("String {1}", juce::String (reading->nearestStandardString())),
                             juce::dontSendNotification);
    }
    message.setText (studio.isInputOn() ? gc::tr ("Play a single string") : gc::tr ("Turn on the guitar input to tune"),
                     juce::dontSendNotification);
    referenceLabel.setText (gc::tr ("A4 = {1} Hz", juce::String (juce::roundToInt (studio.reference()))),
                            juce::dontSendNotification);
    // The Swift Stepper is announced with its label: "A4 = 440 Hz".
    referenceDown.setTitle (gc::tr ("{1}: decrease", referenceLabel.getText()));
    referenceUp.setTitle (gc::tr ("{1}: increase", referenceLabel.getText()));
    referenceDown.setEnabled (studio.reference() > studio::TunerReading::minReference);
    referenceUp.setEnabled (studio.reference() < studio::TunerReading::maxReference);

    for (auto* c : std::initializer_list<juce::Component*> { &note, &octave, &gauge, &centsLabel, &frequencyLabel, &stringLabel })
        c->setVisible (hasReading);
    message.setVisible (! hasReading);
    if (had != hasReading)
    {
        if (auto* parent = getParentComponent())
            parent->resized(); // the height changes with the state
    }
    resized();
    repaint();
}

int TunerView::preferredHeight() const
{
    const int top = hasReading ? readingHeight + gap + gaugeHeight + gap + captionHeight : hintHeight;
    return top + gap + referenceHeight;
}

void TunerView::resized()
{
    auto area = getLocalBounds();
    if (hasReading)
    {
        auto row = area.removeFromTop (readingHeight);
        const auto noteWidth = juce::roundToInt (juce::GlyphArrangement::getStringWidth (note.getFont(), note.getText())) + 6;
        const auto octaveWidth = 28;
        auto centre = row.withSizeKeepingCentre (noteWidth + octaveWidth, readingHeight);
        note.setBounds (centre.removeFromLeft (noteWidth));
        octave.setBounds (centre.withTrimmedBottom (14));
        area.removeFromTop (gap);
        gauge.setBounds (area.removeFromTop (gaugeHeight));
        area.removeFromTop (gap);
        auto caption = area.removeFromTop (captionHeight);
        const auto third = caption.getWidth() / 3;
        centsLabel.setBounds (caption.removeFromLeft (third));
        stringLabel.setBounds (caption.removeFromRight (third));
        frequencyLabel.setBounds (caption);
    }
    else
    {
        auto hint = area.removeFromTop (hintHeight);
        hint.removeFromTop (40);
        message.setBounds (hint);
    }
    area.removeFromTop (gap);
    auto row = area.removeFromTop (referenceHeight);
    // HStack { Text("A4 = 440 Hz").font(.caption); stepper }, centred.
    const auto labelWidth = juce::GlyphArrangement::getStringWidthInt (referenceLabel.getFont(), referenceLabel.getText()) + 2;
    auto content = row.withSizeKeepingCentre (labelWidth + 6 + practice::Stepper::preferredWidth, practice::Stepper::preferredHeight);
    referenceLabel.setBounds (content.removeFromLeft (labelWidth));
    content.removeFromLeft (6);
    referenceStepper.setBounds (content);
}

void TunerView::paint (juce::Graphics& g)
{
    if (hasReading)
        return;
    const auto icon = juce::Rectangle<float> (static_cast<float> (getWidth()) / 2 - 14, 4, 28, 28);
    g.setColour (Theme::colour (*this, inkColourId));
    g.fillPath (tuningFork (icon));
}
} // namespace gc::gui
