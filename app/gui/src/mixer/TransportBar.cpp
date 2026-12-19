#include "gc/gui/mixer/TransportBar.h"

#include "gc/gui/CommandRegistry.h"
#include "gc/gui/Theme.h"
#include "gc/gui/Typography.h"
#include "gc/gui/practice/PracticeFormat.h"
#include "gc/library/TimeFormatting.h"

namespace gc::gui
{
namespace
{
constexpr int spacing = 16;
constexpr int timeWidth = 52;
constexpr int masterWidth = 100;
constexpr int bannerHeight = 30;
const juce::Colour inputOrange (0xffff9500);

juce::Font timeFont() { return Typography::font (TextStyle::callout); }
juce::Font rateFont() { return Typography::font (TextStyle::caption); }

juce::String clock (double seconds) { return juce::String::fromUTF8 (TimeFormatting::clock (seconds).c_str()); }
} // namespace

TransportBar::TransportBar (app::AppController& controller, CommandRegistry* commands)
    : app (controller),
      registry (commands),
      playPause ("playPause", practice::glyphs::play),
      stop ("stop", practice::glyphs::stop),
      record ("record", [] (juce::Rectangle<float> r) { return practice::glyphs::record (r, false); })
{
    setComponentID ("transportBar");
    // Borderless SwiftUI buttons take the tint; .title2 / .title3 symbols.
    playPause.setTint (accentColourId);
    stop.setTint (accentColourId);
    playPause.setGlyphSize (19.0f);
    stop.setGlyphSize (15.0f);
    record.setGlyphSize (17.0f);
    playPause.onClick = [this] { perform (CommandIds::playPause, [this] { app.togglePlayback(); }); };
    stop.onClick = [this] { perform (CommandIds::stop, [this] { app.stopPlayback(); }); };
    record.onClick = [this] { perform (CommandIds::toggleRecording, [this] { app.studioHooks().toggleRecording(); }); };

    position.setComponentID ("position");
    position.setSliderStyle (juce::Slider::LinearHorizontal);
    position.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    position.onDragStart = [this] { scrubbing = position.getValue(); };
    position.onValueChange = [this] {
        if (scrubbing)
        {
            scrubbing = position.getValue();
            current = clock (*scrubbing);
            repaint (currentArea);
        }
        else
            app.seek (position.getValue()); // a click on the track
    };
    position.onDragEnd = [this] {
        if (! scrubbing)
            return;
        const auto target = *scrubbing;
        scrubbing.reset();
        app.seek (target);
    };

    inputOn.setBordered (true);
    inputOn.setFixedTint (inputOrange);
    inputOn.onClick = [this] {
        app.studioHooks().setInput (false);
        refresh();
    };
    clearLoop.setComponentID ("clearLoop");
    clearLoop.onClick = [this] { app.setLoop (std::nullopt); };

    master.setComponentID ("masterVolume");
    master.setSliderStyle (juce::Slider::LinearHorizontal);
    master.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    master.setRange (0.0, 1.0);
    master.onValueChange = [this] {
        const auto volume = static_cast<float> (master.getValue());
        app.updateMixer ([volume] (MixerState& state) { state.masterVolume = volume; });
    };

    for (juce::Component* child : std::initializer_list<juce::Component*> { &playPause, &stop, &record, &position, &master })
        addAndMakeVisible (child);
    addChildComponent (inputOn);
    addChildComponent (clearLoop);
    setSize (600, preferredHeight);

    app.addListener (this);
    gc::Localization::shared().addListener (this);
    refresh();
    startTimerHz (20);
}

TransportBar::~TransportBar()
{
    stopTimer();
    gc::Localization::shared().removeListener (this);
    app.removeListener (this);
}

void TransportBar::perform (int commandID, const std::function<void()>& fallback)
{
    // The same path as the menus and shortcuts when the registry is there.
    if (registry != nullptr && registry->commandManager().invokeDirectly (static_cast<juce::CommandID> (commandID), false))
    {
        refresh();
        return;
    }
    fallback();
    refresh();
}

juce::String TransportBar::withShortcut (const juce::String& text, int commandID) const
{
    if (registry == nullptr)
        return text;
    const auto* mappings = registry->commandManager().getKeyMappings();
    if (mappings == nullptr)
        return text;
    const auto keys = mappings->getKeyPressesAssignedToCommand (static_cast<juce::CommandID> (commandID));
    if (keys.isEmpty())
        return text;
    return text + " (" + keys.getFirst().getTextDescriptionWithIcons() + ")";
}

void TransportBar::refresh()
{
    const auto playing = app.isPlaying();
    playPause.setGlyph (playing ? practice::IconButton::Glyph (practice::glyphs::pause)
                                : practice::IconButton::Glyph (practice::glyphs::play));
    playPause.setTitle (playing ? gc::tr ("Pause") : gc::tr ("Play"));
    playPause.setTooltip (withShortcut (playPause.getTitle(), CommandIds::playPause));
    stop.setTitle (gc::tr ("Stop"));
    stop.setTooltip (withShortcut (stop.getTitle(), CommandIds::stop));

    const auto& studio = app.studioHooks();
    const auto recording = studio.isRecording();
    record.setGlyph ([recording] (juce::Rectangle<float> r) { return practice::glyphs::record (r, recording); });
    record.setFixedTint (recording ? std::optional<juce::Colour> (practice::red()) : std::nullopt);
    record.setTint (secondaryTextColourId);
    record.setEnabled (recording || ! studio.isRecordingBlocked());
    const auto reason = studio.recordingBlockReason();
    blockReason = reason ? juce::String::fromUTF8 (reason->c_str()) : juce::String();
    record.setTooltip (blockReason.isNotEmpty() ? blockReason : gc::tr ("Record a take (R)"));
    lastStudio = { studio.isInputOn(), recording, blockReason };

    inputOn.setText (gc::tr ("Input on"));
    inputOn.setTooltip (gc::tr ("Turn off guitar input and monitoring"));
    inputOn.setTitle (inputOn.getTooltip());
    inputOn.setVisible (studio.isInputOn() && ! recording);
    clearLoop.setButtonText (gc::tr ("Clear Loop"));
    clearLoop.setVisible (blockReason.isNotEmpty() && app.loop().has_value());
    const auto height = preferredHeight + (blockReason.isNotEmpty() ? bannerHeight : 0);
    if (getHeight() != height)
        setSize (getWidth(), height);
    record.setTitle (recording ? gc::tr ("Stop Recording") : gc::tr ("Record"));

    position.setTitle (gc::tr ("Playback position"));
    master.setTitle (gc::tr ("Master volume"));
    const auto duration = app.engine().duration();
    position.setRange (0.0, juce::jmax (duration, 0.1), 0.0);
    total = clock (duration);
    master.setValue (app.mixer() ? app.mixer()->masterVolume : 1.0f, juce::dontSendNotification);
    rate = practice::rateBadgeText (app.practice().rate);
    tick();
    resized();
    repaint();
}

void TransportBar::tick()
{
    app.dispatchNotifications();
    // The studio has no notification of its own here: pick up input and block changes.
    const auto& studio = app.studioHooks();
    const auto reason = studio.recordingBlockReason();
    if (! (lastStudio == StudioState { studio.isInputOn(), studio.isRecording(),
                                       reason ? juce::String::fromUTF8 (reason->c_str()) : juce::String() }))
    {
        refresh();
        return;
    }
    const auto time = scrubbing.value_or (app.currentTime());
    if (! scrubbing)
        position.setValue (time, juce::dontSendNotification);
    const auto text = clock (time);
    if (text != current)
    {
        current = text;
        repaint (currentArea);
    }
}

void TransportBar::resized()
{
    auto all = getLocalBounds();
    bannerArea = blockReason.isNotEmpty() ? all.removeFromTop (bannerHeight) : juce::Rectangle<int>();
    if (clearLoop.isVisible())
    {
        const auto w = juce::GlyphArrangement::getStringWidthInt (getLookAndFeel().getTextButtonFont (clearLoop, 22),
                                                                  clearLoop.getButtonText()) + 24;
        clearLoop.setBounds (bannerArea.reduced (18, 4).removeFromRight (w));
    }
    auto bounds = all.reduced (18, 12);
    playPause.setBounds (bounds.removeFromLeft (28));
    bounds.removeFromLeft (spacing);
    stop.setBounds (bounds.removeFromLeft (22));
    bounds.removeFromLeft (spacing);
    record.setBounds (bounds.removeFromLeft (24));
    bounds.removeFromLeft (spacing);
    if (inputOn.isVisible())
    {
        const auto w = inputOn.idealWidth();
        inputOn.setBounds (bounds.removeFromLeft (w).withSizeKeepingCentre (w, 26));
        bounds.removeFromLeft (spacing);
    }

    rateArea = bounds.removeFromRight (practice::textWidth (rateFont(), rate) + 2);
    bounds.removeFromRight (spacing);
    master.setBounds (bounds.removeFromRight (masterWidth));
    bounds.removeFromRight (6);
    speakerArea = bounds.removeFromRight (16).withSizeKeepingCentre (16, 16);
    bounds.removeFromRight (spacing);

    currentArea = bounds.removeFromLeft (timeWidth);
    bounds.removeFromLeft (10);
    totalArea = bounds.removeFromRight (timeWidth);
    bounds.removeFromRight (10);
    position.setBounds (bounds);
}

void TransportBar::paint (juce::Graphics& g)
{
    g.fillAll (Theme::colour (*this, panelBackgroundColourId));
    g.setColour (Theme::colour (*this, separatorColourId));
    g.fillRect (0, 0, getWidth(), 1);

    const auto secondary = Theme::colour (*this, secondaryTextColourId);
    if (! bannerArea.isEmpty())
    {
        // Swift: Label (reason, systemImage: "record.circle") in a strip above the bar.
        auto banner = bannerArea.reduced (18, 0);
        if (clearLoop.isVisible())
            banner.setRight (clearLoop.getX() - 8);
        const auto icon = banner.removeFromLeft (16).withSizeKeepingCentre (14, 14).toFloat();
        g.setColour (secondary);
        g.drawEllipse (icon.reduced (0.75f), 1.3f);
        g.fillEllipse (icon.reduced (4.0f));
        banner.removeFromLeft (6);
        g.setColour (Theme::colour (*this, primaryTextColourId));
        g.setFont (Typography::font (TextStyle::callout));
        g.drawFittedText (blockReason, banner, juce::Justification::centredLeft, 1);
        g.setColour (Theme::colour (*this, separatorColourId));
        g.fillRect (0, bannerArea.getBottom(), getWidth(), 1);
    }
    g.setColour (secondary);
    g.setFont (timeFont());
    g.drawText (current, currentArea, juce::Justification::centredRight, false);
    g.drawText (total, totalArea, juce::Justification::centredLeft, false);
    g.fillPath (practice::glyphs::speaker (speakerArea.toFloat()));

    const auto changed = ! juce::exactlyEqual (app.practice().rate, 1.0f);
    g.setColour (Theme::colour (*this, changed ? accentColourId : tertiaryTextColourId));
    g.setFont (rateFont());
    g.drawText (rate, rateArea, juce::Justification::centred, false);
}

void TransportBar::appControllerChanged() { refresh(); }

void TransportBar::languageChanged() { refresh(); }

void TransportBar::timerCallback() { tick(); }
juce::String TransportBar::tooltipAt (juce::Point<int> position) const
{
    return rateArea.expanded (4, 0).contains (position) ? gc::tr ("Playback speed") : juce::String();
}
} // namespace gc::gui
