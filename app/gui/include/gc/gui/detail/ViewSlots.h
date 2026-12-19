#pragma once

#include "gc/support/Uuid.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

namespace gc::app
{
class AppController;
}

namespace gc::gui
{
/** Mount points for views that other packages build (WP15 practice, mixer and
    transport; WP16 practice display, statistics and lyrics editor; WP17 takes,
    guitar and settings windows). The library shell (RootComponent, SongDetail)
    asks these factories for the components and shows a placeholder for every
    empty one, so a package plugs in by setting one field in
    `GuitarCompanionApplication` (see `makeAppViewSlots` there).

    Sizing contract for mounted components: the component sets its own height
    (in its constructor and with `setSize (getWidth(), h)` whenever its content
    needs more or less room); the host sets the width and re-lays out when the
    height changes. Components keep their own `AppController::Listener`.

    Every factory is called on the message thread; the component it returns is
    owned by the host and destroyed before the controller. */
struct ViewSlots
{
    /** A component for one song (the song currently shown in the detail column). */
    using SongView = std::function<std::unique_ptr<juce::Component> (app::AppController&, const Uuid& songID)>;
    /** A component that follows the controller's state on its own. */
    using AppView = std::function<std::unique_ptr<juce::Component> (app::AppController&)>;

    /** WP16: chord guide / lyrics reader / songbook (Swift `PracticeDisplayView`),
        shown at the top of a loaded song, above the practice view. */
    SongView practiceDisplay;
    /** WP15: waveform, chord lane, tempo/key bar, loops, speed and pitch
        (Swift `PracticeView` without its display). */
    SongView practice;
    /** WP15: the mixer (Swift `MixerView`). */
    SongView mixer;
    /** WP17: the takes list (Swift `TakesView`). */
    SongView takes;
    /** WP15: the transport bar under the detail column while a song is loaded. */
    AppView transportBar;
    /** WP16: practice statistics, shown instead of the song detail. */
    AppView statistics;
    /** WP16: the lyrics editor sheet, shown while `editingLyrics()` is on. */
    SongView lyricsEditor;

    /** WP17: opens (or brings to front) the guitar window. */
    std::function<void()> showGuitarWindow;
    /** WP17: opens (or brings to front) the settings window. */
    std::function<void()> showSettings;
};

/** The stand-in for an empty slot: a dashed outline with the slot's name
    (development only, never translated; it disappears when the slot is filled). */
class SlotPlaceholder final : public juce::Component
{
public:
    SlotPlaceholder (const juce::String& slotName, int height);
    void paint (juce::Graphics&) override;

private:
    juce::String slotName;
};

/** The slot's component, or a placeholder of `placeholderHeight` when the slot is empty. */
std::unique_ptr<juce::Component> makeSlot (const ViewSlots::SongView& factory, app::AppController& app,
                                           const Uuid& songID, const juce::String& name, int placeholderHeight);
std::unique_ptr<juce::Component> makeSlot (const ViewSlots::AppView& factory, app::AppController& app,
                                           const juce::String& name, int placeholderHeight);
} // namespace gc::gui
