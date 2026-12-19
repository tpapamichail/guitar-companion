#include "gc/gui/studio/GuitarPanel.h"
#include "gc/gui/Typography.h"

#include "gc/gui/Theme.h"
#include "gc/gui/studio/StudioFormat.h"

#include <algorithm>
#include <cmath>

namespace gc::gui
{
namespace
{
constexpr int outer = 16, cardPadding = 16, spacing = 12;
constexpr int headerHeight = 28, meterHeight = 14, disclosureHeight = 24, pickerHeight = 28;
constexpr int toneHeight = 34, knobHeight = 22, knobSpacing = 9, minimumTitleWidth = 92, valueWidth = 52;
constexpr int bufferSizes[] = { 64, 128, 256, 512, 1024 };
constexpr const char* toneIds[] = { "tone.clean", "tone.crunch", "tone.lead" };
constexpr const char* toneNames[] = { "Clean", "Crunch", "Lead" };
constexpr double nudgeLimit = 200;

juce::String utf8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }

/** SF Symbol "hifispeaker" stand-in. */
juce::Path speakerGlyph (juce::Rectangle<float> area)
{
    juce::Path p;
    p.addRoundedRectangle (0.0f, 0.0f, 8.0f, 12.0f, 1.5f);
    juce::Path holes;
    holes.addEllipse (2.5f, 1.6f, 3.0f, 3.0f);
    holes.addEllipse (1.6f, 5.6f, 4.8f, 4.8f);
    holes.applyTransform (juce::AffineTransform::scale (-1.0f, 1.0f, 4.0f, 0.0f));
    p.addPath (holes);
    p.setUsingNonZeroWinding (true);
    p.applyTransform (p.getTransformToScaleToFit (area, true));
    return p;
}
} // namespace

GuitarPanel::GuitarPanel (app::StudioController& controller) : studio (controller), tuner (controller)
{
    setComponentID ("guitarPanel");

    inputSwitch.setComponentID ("guitarInput");
    inputSwitch.onClick = [this] {
        if (! updating)
            studio.setInput (inputSwitch.getToggleState());
    };
    addAndMakeVisible (inputSwitch);
    makeLabel (latencyLabel, "latency", true).setJustificationType (juce::Justification::centredRight);
    latencyLabel.setFont (Typography::font (TextStyle::body));
    addChildComponent (meter);
    addAndMakeVisible (tuner);

    deviceDisclosure.setComponentID ("deviceDisclosure");
    makeLabel (deviceLabel, "deviceLabel");
    makeLabel (channelLabel, "channelLabel");
    makeLabel (bufferLabel, "bufferLabel");
    deviceBox.setComponentID ("device");
    channelBox.setComponentID ("channel");
    bufferBox.setComponentID ("buffer");
    for (int i = 0; i < (int) std::size (bufferSizes); ++i)
        bufferBox.addItem (juce::String (bufferSizes[i]), i + 1);
    deviceBox.onChange = [this] {
        if (updating)
            return;
        const auto index = deviceBox.getSelectedItemIndex();
        const auto& devices = studio.inputDevices();
        studio.setInputDevice (index > 0 && index <= (int) devices.size() ? devices[(size_t) index - 1].name : std::string());
    };
    channelBox.onChange = [this] {
        if (! updating && channelBox.getSelectedItemIndex() >= 0)
            studio.setInputChannel (channelBox.getSelectedItemIndex());
    };
    bufferBox.onChange = [this] {
        const auto index = bufferBox.getSelectedItemIndex();
        if (! updating && index >= 0)
            studio.setBufferFrames (bufferSizes[index]);
    };

    ampTitle.setComponentID ("ampTitle");
    ampTitle.setFont (Typography::font (TextStyle::body, FontWeight::semibold));
    ampTitle.setBorderSize ({});
    addAndMakeVisible (ampTitle);
    monitorSwitch.setComponentID ("monitor");
    monitorSwitch.onClick = [this] {
        if (updating)
            return;
        auto s = studio.settings();
        s.monitoring = monitorSwitch.getToggleState();
        studio.setSettings (s);
    };
    addAndMakeVisible (monitorSwitch);

    for (size_t i = 0; i < toneButtons.size(); ++i)
    {
        auto& button = toneButtons[i];
        button.setComponentID (toneIds[i]);
        button.setToggleable (true); // a screen reader announces the selected tone (Swift `.isSelected`)
        button.onClick = [this, i] { studio.applyTone (RigSettings::allPresets[i]); };
        addAndMakeVisible (button);
    }

    knobs.push_back ({ "gain", "Gain", &RigSettings::inputGainDB, RigSettings::gainMin, RigSettings::gainMax, true, {}, {}, {} });
    knobs.push_back ({ "bass", "Bass", &RigSettings::bass, RigSettings::toneMin, RigSettings::toneMax, true, {}, {}, {} });
    knobs.push_back ({ "mid", "Mid", &RigSettings::mid, RigSettings::toneMin, RigSettings::toneMax, true, {}, {}, {} });
    knobs.push_back ({ "treble", "Treble", &RigSettings::treble, RigSettings::toneMin, RigSettings::toneMax, true, {}, {}, {} });
    knobs.push_back ({ "drive", "Drive", &RigSettings::drive, 0.0f, 1.0f, false, {}, {}, {} });
    knobs.push_back ({ "delay", "Delay", &RigSettings::delayMix, 0.0f, 1.0f, false, {}, {}, {} });
    knobs.push_back ({ "feedback", "Feedback", &RigSettings::delayFeedback, 0.0f, 0.9f, false, {}, {}, {} });
    knobs.push_back ({ "reverb", "Reverb", &RigSettings::reverbMix, 0.0f, 1.0f, false, {}, {}, {} });
    knobs.push_back ({ "volume", "Volume", &RigSettings::outputVolume, 0.0f, 1.0f, false, {}, {}, {} });
    for (auto& knob : knobs)
        setupKnob (knob);

    makeLabel (delayTimeLabel, "delayTime.title");
    makeLabel (delayTimeValue, "value.delayTime", true).setJustificationType (juce::Justification::centredRight);
    delayTimeSlider.setComponentID ("delayTime");
    delayTimeSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    delayTimeSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    delayTimeSlider.setRange (RigSettings::delayTimeMin, RigSettings::delayTimeMax);
    delayTimeSlider.textFromValueFunction = [] (double v) { return StudioFormat::milliseconds (v); };
    delayTimeSlider.onValueChange = [this] {
        if (updating)
            return;
        auto s = studio.settings();
        s.delayTime = delayTimeSlider.getValue();
        studio.setSettings (s);
    };
    addChildComponent (delayTimeSlider);

    pluginDisclosure.setComponentID ("pluginDisclosure");
    makeLabel (pluginLabel, "pluginLabel");
    makeLabel (pluginStatus, "pluginStatus", true).setFont (Typography::font (TextStyle::caption));
    pluginStatus.setJustificationType (juce::Justification::topLeft);
    pluginBox.setComponentID ("plugin");
    pluginBox.onChange = [this] {
        if (updating)
            return;
        const auto index = pluginBox.getSelectedItemIndex();
        const auto& plugins = studio.plugins();
        studio.loadPlugin (index > 0 && index <= (int) plugins.size()
                               ? std::optional<PluginReference> (plugins[(size_t) index - 1].reference)
                               : std::nullopt);
    };
    showPluginButton.setComponentID ("showPlugin");
    showPluginButton.onClick = [this] {
        if (onShowPluginEditor)
            onShowPluginEditor();
    };
    scanButton.setComponentID ("scanPlugins");
    scanButton.onClick = [this] { studio.scanPlugins(); };

    recordingDisclosure.setComponentID ("recordingDisclosure");
    makeLabel (nudgeTitle, "nudgeTitle");
    makeLabel (nudgeValue, "nudge").setJustificationType (juce::Justification::centredRight);
    makeLabel (nudgeHelp, "nudgeHelp", true).setFont (Typography::font (TextStyle::caption));
    nudgeHelp.setJustificationType (juce::Justification::topLeft);
    nudgeDown.setComponentID ("nudgeDown");
    nudgeUp.setComponentID ("nudgeUp");
    nudgeDown.setConnectedEdges (juce::Button::ConnectedOnRight);
    nudgeUp.setConnectedEdges (juce::Button::ConnectedOnLeft);
    const auto nudge = [this] (double delta) {
        auto s = studio.settings();
        s.latencyNudgeMS = std::clamp (s.latencyNudgeMS + delta, -nudgeLimit, nudgeLimit);
        studio.setSettings (s);
    };
    nudgeDown.onClick = [nudge] { nudge (-1); };
    nudgeUp.onClick = [nudge] { nudge (1); };

    for (auto* disclosure : { &deviceDisclosure, &pluginDisclosure, &recordingDisclosure })
    {
        disclosure->onClick = [this] {
            refresh();
            setSize (getWidth(), preferredHeight());
        };
        addAndMakeVisible (*disclosure);
    }
    for (auto* c : std::initializer_list<juce::Component*> { &deviceBox, &channelBox, &bufferBox, &pluginBox,
                                                              &showPluginButton, &scanButton, &nudgeDown, &nudgeUp })
        addChildComponent (*c);

    studio.addListener (this);
    gc::Localization::shared().addListener (this);
    studio.refreshDevices();
    relabel();
    lookAndFeelChanged();
    setSize (400, preferredHeight());
}

GuitarPanel::~GuitarPanel()
{
    gc::Localization::shared().removeListener (this);
    studio.removeListener (this);
}

juce::Label& GuitarPanel::makeLabel (juce::Label& label, const juce::String& id, bool secondary)
{
    label.setComponentID (id);
    label.setBorderSize ({});
    label.setFont (Typography::font (TextStyle::body));
    label.getProperties().set ("secondary", secondary);
    label.setInterceptsMouseClicks (false, false);
    addChildComponent (label);
    return label;
}

void GuitarPanel::setupKnob (Knob& knob)
{
    knob.label = std::make_unique<juce::Label>();
    knob.valueLabel = std::make_unique<juce::Label>();
    knob.slider = std::make_unique<juce::Slider> (juce::Slider::LinearHorizontal, juce::Slider::NoTextBox);
    makeLabel (*knob.label, juce::String ("knob.") + knob.id + ".title");
    makeLabel (*knob.valueLabel, juce::String ("value.") + knob.id, true).setJustificationType (juce::Justification::centredRight);
    knob.slider->setComponentID (juce::String ("knob.") + knob.id);
    knob.slider->setRange (knob.minimum, knob.maximum);
    // A screen reader reads the value like the label beside it.
    knob.slider->textFromValueFunction = [decibels = knob.decibels] (double v) {
        return decibels ? StudioFormat::decibels ((float) v) : StudioFormat::percent ((float) v);
    };
    auto* slider = knob.slider.get();
    const auto member = knob.value;
    slider->onValueChange = [this, slider, member] {
        if (updating)
            return;
        auto s = studio.settings();
        s.*member = static_cast<float> (slider->getValue());
        studio.setSettings (s);
    };
    addChildComponent (*slider);
}

void GuitarPanel::studioChanged() { refresh(); }

void GuitarPanel::languageChanged() { relabel(); }

void GuitarPanel::relabel()
{
    inputSwitch.setButtonText (gc::tr ("Guitar Input"));
    latencyLabel.setTooltip (gc::tr ("Monitoring latency"));
    deviceDisclosure.setButtonText (gc::tr ("Device and buffer"));
    deviceLabel.setText (gc::tr ("Device"), juce::dontSendNotification);
    channelLabel.setText (gc::tr ("Channel"), juce::dontSendNotification);
    bufferLabel.setText (gc::tr ("Buffer"), juce::dontSendNotification);
    ampTitle.setText (gc::tr ("Amp & Effects"), juce::dontSendNotification);
    monitorSwitch.setButtonText (gc::tr ("Monitor Guitar"));
    for (auto& knob : knobs)
    {
        knob.label->setText (gc::tr (knob.title), juce::dontSendNotification);
        knob.slider->setTitle (gc::tr (knob.title)); // Swift: Slider.accessibilityLabel(title)
    }
    delayTimeLabel.setText (gc::tr ("Delay time"), juce::dontSendNotification);
    delayTimeSlider.setTitle (gc::tr ("Delay time"));
    deviceBox.setTitle (gc::tr ("Device"));
    channelBox.setTitle (gc::tr ("Channel"));
    bufferBox.setTitle (gc::tr ("Buffer"));
    pluginBox.setTitle (gc::tr ("Effect"));
    for (size_t i = 0; i < toneButtons.size(); ++i)
        toneButtons[i].setTitle (gc::tr (toneNames[i])); // the text adds a check mark
    nudgeDown.setTitle (gc::tr ("{1}: decrease", gc::tr ("Latency correction")));
    nudgeUp.setTitle (gc::tr ("{1}: increase", gc::tr ("Latency correction")));
    pluginDisclosure.setButtonText (gc::tr ("Effect Plug-in"));
    pluginLabel.setText (gc::tr ("Effect"), juce::dontSendNotification);
    showPluginButton.setButtonText (gc::tr ("Show Effect Interface"));
    recordingDisclosure.setButtonText (gc::tr ("Recording"));
    nudgeTitle.setText (gc::tr ("Latency correction"), juce::dontSendNotification);
    nudgeHelp.setText (gc::tr ("Measured input and output latency is compensated automatically. Increase the "
                               "correction if takes sound late, decrease it if they sound early."),
                       juce::dontSendNotification);
    refresh();
}

void GuitarPanel::lookAndFeelChanged()
{
    for (auto* child : getChildren())
        if (auto* label = dynamic_cast<juce::Label*> (child))
            label->setColour (juce::Label::textColourId,
                              Theme::colour (*this, (bool) label->getProperties()["secondary"] ? secondaryTextColourId
                                                                                                 : primaryTextColourId));
    for (auto& button : toneButtons)
    {
        button.setColour (juce::TextButton::buttonColourId, Theme::colour (*this, secondaryTextColourId).withMultipliedAlpha (0.12f));
        button.setColour (juce::TextButton::buttonOnColourId, Theme::colour (*this, accentColourId).withAlpha (0.22f));
        button.setColour (juce::TextButton::textColourOffId, Theme::colour (*this, primaryTextColourId));
        button.setColour (juce::TextButton::textColourOnId, Theme::colour (*this, inkColourId));
    }
    std::vector<juce::Slider*> sliders { &delayTimeSlider };
    for (auto& knob : knobs)
        sliders.push_back (knob.slider.get());
    for (auto* slider : sliders)
    {
        slider->setColour (juce::Slider::backgroundColourId, Theme::colour (*this, secondaryTextColourId).withMultipliedAlpha (0.25f));
        slider->setColour (juce::Slider::thumbColourId, Theme::colour (*this, inkColourId));
    }
    repaint();
}

void GuitarPanel::fillDevices()
{
    const auto& devices = studio.inputDevices();
    const auto& settings = studio.settings();
    deviceBox.clear (juce::dontSendNotification);
    deviceBox.addItem (gc::tr ("System Default"), 1);
    int selected = 1;
    for (size_t i = 0; i < devices.size(); ++i)
    {
        deviceBox.addItem (utf8 (devices[i].name), (int) i + 2);
        if (settings.inputDeviceName == devices[i].name)
            selected = (int) i + 2;
    }
    deviceBox.setSelectedId (selected, juce::dontSendNotification);

    const auto labels = studio.channelLabels();
    channelBox.clear (juce::dontSendNotification);
    for (size_t i = 0; i < labels.size(); ++i)
        channelBox.addItem (utf8 (labels[i]), (int) i + 1);
    channelBox.setSelectedId (std::clamp (settings.inputChannel, 0, (int) labels.size() - 1) + 1, juce::dontSendNotification);

    const auto* found = std::find (std::begin (bufferSizes), std::end (bufferSizes), settings.bufferFrames);
    if (found != std::end (bufferSizes))
        bufferBox.setSelectedId ((int) (found - std::begin (bufferSizes)) + 1, juce::dontSendNotification);
    else
        bufferBox.setText (juce::String (settings.bufferFrames), juce::dontSendNotification);
}

void GuitarPanel::fillPlugins()
{
    const auto& plugins = studio.plugins();
    const auto& chosen = studio.settings().pluginID;
    pluginBox.clear (juce::dontSendNotification);
    pluginBox.addItem (gc::tr ("None"), 1);
    int selected = 1;
    for (size_t i = 0; i < plugins.size(); ++i)
    {
        pluginBox.addItem (StudioFormat::pluginTitle (plugins[i]), (int) i + 2);
        if (chosen == plugins[i].reference)
            selected = (int) i + 2;
    }
    pluginBox.setSelectedId (selected, juce::dontSendNotification);
}

void GuitarPanel::refresh()
{
    const juce::ScopedValueSetter<bool> guard (updating, true);
    const auto& s = studio.settings();

    inputSwitch.setToggleState (studio.isInputOn(), juce::dontSendNotification);
    latencyLabel.setText (StudioFormat::latency (studio.latency()), juce::dontSendNotification);
    latencyLabel.setVisible (studio.isInputOn());
    meter.setVisible (studio.isInputOn());
    meter.setLevel (studio.inputPeak(), studio.isClipping());

    fillDevices();
    const bool deviceOpen = deviceDisclosure.getToggleState();
    for (auto* c : std::initializer_list<juce::Component*> { &deviceLabel, &channelLabel, &bufferLabel, &deviceBox,
                                                              &channelBox, &bufferBox })
        c->setVisible (deviceOpen);

    monitorSwitch.setToggleState (s.monitoring, juce::dontSendNotification);
    const auto active = s.activeTone();
    for (size_t i = 0; i < toneButtons.size(); ++i)
    {
        const bool selected = active == RigSettings::allPresets[i];
        toneButtons[i].setToggleState (selected, juce::dontSendNotification);
        toneButtons[i].setButtonText ((selected ? juce::String::fromUTF8 ("\xe2\x9c\x93 ") : juce::String())
                                      + gc::tr (toneNames[i]));
    }

    const bool delayOn = s.delayMix > 0;
    for (auto& knob : knobs)
    {
        const bool visible = std::string (knob.id) != "feedback" || delayOn;
        const auto value = s.*knob.value;
        knob.slider->setValue (value, juce::dontSendNotification);
        knob.valueLabel->setText (knob.decibels ? StudioFormat::decibels (value) : StudioFormat::percent (value),
                                  juce::dontSendNotification);
        for (auto* c : std::initializer_list<juce::Component*> { knob.label.get(), knob.valueLabel.get(), knob.slider.get() })
            c->setVisible (visible);
    }
    delayTimeSlider.setValue (s.delayTime, juce::dontSendNotification);
    delayTimeValue.setText (StudioFormat::milliseconds (s.delayTime), juce::dontSendNotification);
    for (auto* c : std::initializer_list<juce::Component*> { &delayTimeLabel, &delayTimeValue, &delayTimeSlider })
        c->setVisible (delayOn);

    fillPlugins();
    const bool pluginOpen = pluginDisclosure.getToggleState();
    showPluginButton.setEnabled (studio.hasPlugin());
    scanButton.setEnabled (! studio.isScanningPlugins());
    scanButton.setButtonText (studio.isScanningPlugins() ? gc::tr ("Scanning…") : gc::tr ("Scan for Plug-ins"));
    pluginStatus.setText (studio.isScanningPlugins() ? gc::tr ("Looking for effect plug-ins. This can take a while the first time.")
                          : studio.plugins().empty()
                              ? gc::tr ("No effect plug-ins found yet. Scan to find the VST3, AU and LV2 effects installed on this computer.")
                              : juce::String(),
                          juce::dontSendNotification);
    for (auto* c : std::initializer_list<juce::Component*> { &pluginLabel, &pluginBox, &showPluginButton, &scanButton })
        c->setVisible (pluginOpen);
    pluginStatus.setVisible (pluginOpen && pluginStatus.getText().isNotEmpty());

    const bool recordingOpen = recordingDisclosure.getToggleState();
    nudgeValue.setText (StudioFormat::signedMilliseconds (s.latencyNudgeMS), juce::dontSendNotification);
    nudgeDown.setEnabled (s.latencyNudgeMS > -nudgeLimit);
    nudgeUp.setEnabled (s.latencyNudgeMS < nudgeLimit);
    for (auto* c : std::initializer_list<juce::Component*> { &nudgeTitle, &nudgeValue, &nudgeHelp, &nudgeDown, &nudgeUp })
        c->setVisible (recordingOpen);

    if (getWidth() > 0 && getHeight() != preferredHeight())
        setSize (getWidth(), preferredHeight());
    else
        resized();
    repaint();
}

int GuitarPanel::preferredHeight() const { return const_cast<GuitarPanel*> (this)->layout (std::max (getWidth(), 300), false); }

void GuitarPanel::resized() { layout (getWidth(), true); }

int GuitarPanel::layout (int width, bool apply)
{
    const auto place = [apply] (juce::Component& c, juce::Rectangle<int> r) {
        if (apply)
            c.setBounds (r);
    };
    // Titles get at least the Swift 92 points, more when a translation is longer.
    int titleWidth = minimumTitleWidth;
    for (auto* label : { knobs.front().label.get(), &delayTimeLabel, &deviceLabel, &channelLabel, &bufferLabel })
        titleWidth = std::max (titleWidth, juce::GlyphArrangement::getStringWidthInt (label->getFont(), label->getText()) + 10);
    for (auto& knob : knobs)
        titleWidth = std::max (titleWidth, juce::GlyphArrangement::getStringWidthInt (knob.label->getFont(), knob.label->getText()) + 10);
    int y = outer;
    const int x = outer, w = width - 2 * outer;
    const int innerX = x + cardPadding, innerW = w - 2 * cardPadding;

    // Input card
    const int inputTop = y;
    y += cardPadding;
    {
        juce::Rectangle<int> row (innerX, y, innerW, headerHeight);
        row.removeFromLeft (30); // guitar glyph
        place (inputSwitch, row.removeFromLeft (std::min (inputSwitch.idealWidth(), row.getWidth())));
        place (latencyLabel, juce::Rectangle<int> (innerX + innerW - 90, y, 90, headerHeight));
        y += headerHeight + spacing;
    }
    if (studio.isInputOn())
    {
        place (meter, { innerX, y, innerW, meterHeight });
        y += meterHeight + spacing;
    }
    const auto tunerHeight = tuner.preferredHeight();
    place (tuner, { innerX, y, innerW, tunerHeight });
    y += tunerHeight + spacing;
    place (deviceDisclosure, { innerX, y, innerW, disclosureHeight });
    y += disclosureHeight;
    if (deviceDisclosure.getToggleState())
    {
        y += 6;
        for (auto [label, box] : { std::pair { &deviceLabel, &deviceBox }, std::pair { &channelLabel, &channelBox },
                                   std::pair { &bufferLabel, &bufferBox } })
        {
            place (*label, { innerX + 16, y, titleWidth, pickerHeight });
            place (*box, { innerX + 16 + titleWidth, y + 1, innerW - 16 - titleWidth, pickerHeight - 2 });
            y += pickerHeight + 4;
        }
    }
    y += cardPadding;
    inputCard = { x, inputTop, w, y - inputTop };
    y += 14;

    // Amp & effects card
    const int ampTop = y;
    y += cardPadding;
    {
        juce::Rectangle<int> row (innerX, y, innerW, headerHeight);
        const auto switchWidth = std::min (monitorSwitch.idealWidth(), innerW / 2);
        place (monitorSwitch, row.removeFromRight (switchWidth));
        row.removeFromLeft (24); // speaker glyph
        place (ampTitle, row);
        y += headerHeight + spacing;
    }
    {
        const int toneWidth = (innerW - 2 * 6) / 3;
        for (size_t i = 0; i < toneButtons.size(); ++i)
            place (toneButtons[i], { innerX + (int) i * (toneWidth + 6), y, toneWidth, toneHeight });
        y += toneHeight + spacing;
    }
    const bool delayOn = studio.settings().delayMix > 0;
    const auto knobRow = [&] (juce::Label& title, juce::Slider& slider, juce::Label& value) {
        place (title, { innerX, y, titleWidth, knobHeight });
        place (value, { innerX + innerW - valueWidth, y, valueWidth, knobHeight });
        place (slider, { innerX + titleWidth + 10, y, innerW - titleWidth - valueWidth - 20, knobHeight });
        y += knobHeight + knobSpacing;
    };
    for (auto& knob : knobs)
    {
        if (std::string (knob.id) == "feedback")
        {
            if (! delayOn)
                continue;
            knobRow (delayTimeLabel, delayTimeSlider, delayTimeValue);
        }
        knobRow (*knob.label, *knob.slider, *knob.valueLabel);
    }
    y += cardPadding - knobSpacing;
    ampCard = { x, ampTop, w, y - ampTop };
    y += 14;

    // Effect plug-in
    place (pluginDisclosure, { x, y, w, disclosureHeight });
    y += disclosureHeight;
    if (pluginDisclosure.getToggleState())
    {
        y += 6;
        place (pluginLabel, { x + 16, y, titleWidth - 16, pickerHeight });
        place (pluginBox, { x + titleWidth, y + 1, w - titleWidth, pickerHeight - 2 });
        y += pickerHeight + 6;
        const int half = (w - 16 - 8) / 2;
        place (showPluginButton, { x + 16, y, half, 26 });
        place (scanButton, { x + 16 + half + 8, y, half, 26 });
        y += 26 + 6;
        if (pluginStatus.getText().isNotEmpty())
        {
            place (pluginStatus, { x + 16, y, w - 16, 32 });
            y += 32;
        }
    }
    y += 10;

    // Recording
    place (recordingDisclosure, { x, y, w, disclosureHeight });
    y += disclosureHeight;
    if (recordingDisclosure.getToggleState())
    {
        y += 6;
        juce::Rectangle<int> row (x + 16, y, w - 16, pickerHeight);
        auto stepper = row.removeFromRight (56).withSizeKeepingCentre (56, 22);
        place (nudgeDown, stepper.removeFromLeft (28));
        place (nudgeUp, stepper);
        row.removeFromRight (8);
        place (nudgeValue, row.removeFromRight (70));
        place (nudgeTitle, row);
        y += pickerHeight + 4;
        place (nudgeHelp, { x + 16, y, w - 16, 48 });
        y += 48;
    }
    return y + outer;
}

void GuitarPanel::paint (juce::Graphics& g)
{
    g.fillAll (Theme::colour (*this, windowBackgroundColourId));
    paintCard (g, *this, inputCard, true);
    paintCard (g, *this, ampCard, false);

    g.setColour (Theme::colour (*this, inkColourId));
    g.fillPath (Theme::guitarGlyph (juce::Rectangle<float> ((float) inputCard.getX() + cardPadding,
                                                            (float) inputCard.getY() + cardPadding + 2, 22, 24)));
    g.setColour (Theme::colour (*this, primaryTextColourId));
    g.fillPath (speakerGlyph (juce::Rectangle<float> ((float) ampCard.getX() + cardPadding,
                                                      (float) ampCard.getY() + cardPadding + 6, 14, 16)));
}
} // namespace gc::gui
