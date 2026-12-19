#include "gc/gui/mixer/ChannelStrip.h"

#include "gc/gui/DisplayNames.h"
#include "gc/gui/Theme.h"
#include "gc/gui/Typography.h"
#include "gc/gui/practice/PracticeFormat.h"
#include "gc/gui/practice/PracticeWidgets.h"
#include "gc/support/Localization.h"

namespace gc::gui
{
namespace
{
constexpr int iconWidth = 24;
constexpr int nameWidth = 88;
constexpr int gainWidth = 58;
constexpr int panWidth = 64;
constexpr int spacing = 10;

/** SF Symbol stand-ins of Theme.symbol(for:): a stem glyph in its colour. */
juce::Path stemGlyph (StemKind kind, juce::Rectangle<float> area)
{
    using namespace practice::glyphs;
    switch (kind)
    {
        case StemKind::vocals: return microphone (area);
        case StemKind::guitar: return Theme::guitarGlyph (area.reduced (1.0f));
        case StemKind::drums: return metronome (area);
        case StemKind::bass: return note (area);
        case StemKind::piano: return sliders (area);
        case StemKind::instrumental:
        case StemKind::other: return speaker (area);
    }
    return speaker (area);
}
} // namespace

ChannelStrip::ChannelStrip (app::AppController& controller, StemKind kind)
    : app (controller), stem (kind), mute ("mute", "M", practice::orange()), solo ("solo", "S", practice::yellow())
{
    setComponentID ("strip." + juce::String (std::string (toString (kind))));
    mute.onClick = [this] { change ([] (ChannelState& c) { c.isMuted = ! c.isMuted; }); };
    solo.onClick = [this] { change ([] (ChannelState& c) { c.isSoloed = ! c.isSoloed; }); };

    volume.setComponentID ("volume");
    volume.setRange (0.0, MixerState::maxVolume);
    volume.onValueChange = [this] {
        const auto v = static_cast<float> (volume.getValue());
        change ([v] (ChannelState& c) { c.volume = v; });
    };
    pan.setComponentID ("pan");
    pan.setRange (-1.0, 1.0);
    pan.setDoubleClickReturnValue (true, 0.0);
    pan.onValueChange = [this] {
        const auto p = static_cast<float> (pan.getValue());
        change ([p] (ChannelState& c) { c.pan = p; });
    };
    for (auto* slider : { &volume, &pan })
    {
        slider->setSliderStyle (juce::Slider::LinearHorizontal);
        slider->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        addAndMakeVisible (*slider);
    }
    addAndMakeVisible (mute);
    addAndMakeVisible (solo);
    refresh();
}

void ChannelStrip::change (const std::function<void (ChannelState&)>& edit)
{
    const auto kind = stem;
    app.updateMixer ([&edit, kind] (MixerState& state) { edit (state[kind]); });
    refresh();
}

void ChannelStrip::refresh()
{
    const auto name = displayName (stem);
    const auto channel = app.mixer() ? (*app.mixer())[stem] : ChannelState();
    mute.setTooltip (gc::tr ("Mute"));
    mute.setTitle (gc::tr ("Mute {1}", name));
    solo.setTooltip (gc::tr ("Solo"));
    solo.setTitle (gc::tr ("Solo {1}", name));
    volume.setTitle (gc::tr ("{1} volume", name));
    pan.setTitle (gc::tr ("{1} pan", name));
    pan.setTooltip (gc::tr ("Pan"));

    mute.setToggleState (channel.isMuted, juce::dontSendNotification);
    solo.setToggleState (channel.isSoloed, juce::dontSendNotification);
    volume.setValue (channel.volume, juce::dontSendNotification);
    pan.setValue (channel.pan, juce::dontSendNotification);
    gain = practice::decibelsText (channel.volume);
    if (muted != channel.isMuted)
    {
        muted = channel.isMuted;
        repaint();
    }
    repaint (gainArea);
}

void ChannelStrip::updateMeter()
{
    const auto silenced = ! app.mixer() || app.mixer()->effectiveGain (stem) == 0.0f;
    const auto newLevel = silenced || ! app.isPlaying() ? 0.0f : juce::jlimit (0.0f, 1.0f, app.engine().meterLevel (stem));
    if (! juce::exactlyEqual (newLevel, level))
    {
        level = newLevel;
        repaint (meterArea.expanded (2));
    }
}

void ChannelStrip::resized()
{
    auto bounds = getLocalBounds();
    iconArea = bounds.removeFromLeft (iconWidth);
    bounds.removeFromLeft (spacing);
    nameArea = bounds.removeFromLeft (nameWidth);
    bounds.removeFromLeft (spacing);
    mute.setBounds (bounds.removeFromLeft (ChannelButton::width).withSizeKeepingCentre (ChannelButton::width, ChannelButton::height));
    bounds.removeFromLeft (spacing);
    solo.setBounds (bounds.removeFromLeft (ChannelButton::width).withSizeKeepingCentre (ChannelButton::width, ChannelButton::height));
    bounds.removeFromLeft (spacing);

    pan.setBounds (bounds.removeFromRight (panWidth).withSizeKeepingCentre (panWidth, 22));
    bounds.removeFromRight (spacing / 2);
    panIconArea = bounds.removeFromRight (14).withSizeKeepingCentre (12, 12);
    bounds.removeFromRight (spacing);
    gainArea = bounds.removeFromRight (gainWidth);
    bounds.removeFromRight (spacing);

    // Volume above a thin meter.
    // VStack(spacing: 2) { Slider; 4 pt capsule }, the slider's track inset.
    auto column = bounds.withSizeKeepingCentre (bounds.getWidth(), 26);
    volume.setBounds (column.removeFromTop (20));
    column.removeFromTop (2);
    meterArea = column.removeFromTop (4);
}

void ChannelStrip::paint (juce::Graphics& g)
{
    if (muted)
    {
        g.setColour (practice::orange().withAlpha (0.08f));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
    }
    g.setColour (Theme::stemColour (stem));
    g.fillPath (stemGlyph (stem, iconArea.toFloat().withSizeKeepingCentre (16.0f, 16.0f)));

    g.setColour (Theme::colour (*this, primaryTextColourId));
    g.setFont (Typography::font (TextStyle::body, FontWeight::medium));
    g.drawFittedText (displayName (stem), nameArea, juce::Justification::centredLeft, 1, 0.9f);

    const auto secondary = Theme::colour (*this, secondaryTextColourId);
    const auto meter = meterArea.toFloat();
    g.setColour (secondary.withMultipliedAlpha (0.13f));
    g.fillRoundedRectangle (meter, 2.0f);
    if (level > 0.0f)
    {
        g.setColour (level >= 1.0f ? practice::orange() : Theme::colour (*this, inkColourId));
        g.fillRoundedRectangle (meter.withWidth (meter.getWidth() * level), 2.0f);
    }

    g.setColour (secondary);
    g.setFont (Typography::font (TextStyle::caption));
    g.drawText (gain, gainArea, juce::Justification::centredRight, false);
    g.setColour (Theme::colour (*this, tertiaryTextColourId)); // .foregroundStyle(.tertiary)
    g.fillPath (practice::glyphs::dial (panIconArea.toFloat()));
}
} // namespace gc::gui
