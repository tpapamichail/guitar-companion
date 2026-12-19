#include "gc/gui/mixer/TransportBar.h"

#include "gc/gui/CommandRegistry.h"
#include "gc/gui/Theme.h"
#include "gc/gui/practice/PracticeFormat.h"
#include "gc/library/TimeFormatting.h"

namespace gc::gui
{
namespace
{
constexpr int spacing = 16;
constexpr int timeWidth = 52;
constexpr int masterWidth = 100;

const juce::Font timeFont() { return juce::FontOptions (13.0f); }
const juce::Font rateFont() { return juce::FontOptions (11.0f); }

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
    playPause.setGlyphSize (20.0f);
    stop.setGlyphSize (16.0f);
    record.setGlyphSize (18.0f);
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
    record.setTooltip (gc::tr ("Record a take (R)"));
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
    auto bounds = getLocalBounds().reduced (18, 12);
    playPause.setBounds (bounds.removeFromLeft (28));
    bounds.removeFromLeft (spacing);
    stop.setBounds (bounds.removeFromLeft (22));
    bounds.removeFromLeft (spacing);
    record.setBounds (bounds.removeFromLeft (24));
    bounds.removeFromLeft (spacing);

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
    g.setColour (secondary);
    g.setFont (timeFont());
    g.drawText (current, currentArea, juce::Justification::centredRight, false);
    g.drawText (total, totalArea, juce::Justification::centredLeft, false);
    g.fillPath (practice::glyphs::speaker (speakerArea.toFloat()));

    const auto changed = ! juce::exactlyEqual (app.practice().rate, 1.0f);
    g.setColour (changed ? Theme::colour (*this, accentColourId) : secondary.withAlpha (0.6f));
    g.setFont (rateFont());
    g.drawText (rate, rateArea, juce::Justification::centred, false);
}

void TransportBar::appControllerChanged() { refresh(); }

void TransportBar::languageChanged() { refresh(); }

void TransportBar::timerCallback() { tick(); }
} // namespace gc::gui
