// Helpers for the practice view, mixer and transport component tests: a real
// AppController on a temporary library (AppFixture) with a loaded song, and
// synthetic mouse and button input.
#pragma once

#include "../../app/AppControllerTestSupport.h"
#include "gc/gui/GcLookAndFeel.h"
#include "gc/gui/Snapshot.h"
#include "gc/gui/Theme.h"
#include "gc/support/Localization.h"

#include <catch2/catch_test_macros.hpp>

namespace gc::test
{
/** A controller with a separated, loaded song (waveform and analysis finished). */
struct LoadedSongFixture : AppFixture
{
    Song song;

    /** `shaped`: stems get a varying envelope (a realistic waveform for snapshots). */
    explicit LoadedSongFixture (std::vector<StemKind> kinds = { StemKind::vocals, StemKind::instrumental },
                                double seconds = 6, std::optional<SongAnalysis> analysis = std::nullopt, bool shaped = false)
    {
        song = addSeparatedSong (kinds, "Practice Song", seconds);
        if (shaped)
            for (const auto& [kind, relative] : song.stems)
            {
                const auto tone = stemSignal (kind, 0.12f);
                writeSignal (paths.songDirectory (song.id).getChildFile (relative), seconds, [tone] (int i) {
                    const auto t = static_cast<float> (i) / 44100.0f;
                    const auto phrase = 0.55f + 0.45f * std::sin (t * 1.3f) * std::sin (t * 0.37f + 0.6f);
                    const auto beat = 0.75f + 0.25f * std::exp (-6.0f * std::fmod (t, 0.625f));
                    return tone (i) * phrase * beat;
                });
            }
        if (analysis)
        {
            song.analysis = *analysis;
            song.analysis->stemsFolder = song.stemsFolder().value();
            app().save (song);
        }
        app().loadPlayer (song);
        executor.drain();
        REQUIRE (app().loadedSongID() == song.id);
    }

    /** The song as the controller holds it now (loops, mixes). */
    Song current() { return app().song (song.id).value(); }
};

/** A stored analysis at `bpm` with A minor and a few chords (no detection run). */
inline SongAnalysis fixtureAnalysis (double bpm = 120)
{
    SongAnalysis analysis;
    analysis.detectedBPM = bpm;
    analysis.bpmConfidence = 0.9;
    analysis.detectedFirstBeat = 0;
    analysis.detectedKey = MusicalKey (9, true);
    analysis.keyConfidence = 0.8;
    analysis.detectedMeter = MeterEstimate { Meter::fourFour, 0, 1, 0.9 };
    analysis.chords = {
        { 0.0, 2.0, Chord (9, Chord::Quality::minor), 0.9 },
        { 2.0, 4.0, Chord (5, Chord::Quality::major), 0.3 },
        { 4.0, 6.0, Chord (0, Chord::Quality::major), 0.8 },
    };
    return analysis;
}

inline juce::MouseEvent mouseEvent (juce::Component& component, juce::Point<float> position, juce::Point<float> downPosition,
                                    bool dragged)
{
    const auto now = juce::Time::getCurrentTime();
    return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), position, juce::ModifierKeys(),
                             juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &component, &component,
                             now, downPosition, now, 1, dragged);
}

/** Press at `from`, move through to `to` and release (a click when they are equal). */
inline void drag (juce::Component& component, juce::Point<float> from, juce::Point<float> to)
{
    component.mouseDown (mouseEvent (component, from, from, false));
    if (from != to)
        component.mouseDrag (mouseEvent (component, to, from, true));
    component.mouseUp (mouseEvent (component, to, from, from != to));
}

/** What a user click on the button does (the components set toggle states themselves). */
inline void press (juce::Button& button)
{
    REQUIRE (button.isEnabled());
    REQUIRE (button.onClick);
    button.onClick();
}

/** The descendant with this component ID, or nullptr. */
template <typename T = juce::Component>
T* find (juce::Component& root, const juce::String& id)
{
    if (root.getComponentID() == id)
        return dynamic_cast<T*> (&root);
    for (auto* child : root.getChildren())
        if (auto* found = find<T> (*child, id))
            return found;
    return nullptr;
}

template <typename T = juce::Component>
T& require (juce::Component& root, const juce::String& id)
{
    auto* found = find<T> (root, id);
    INFO ("component " << id);
    REQUIRE (found != nullptr);
    return *found;
}

/** Whether the component and all its parents up to `root` are visible. */
inline bool shown (const juce::Component& component, const juce::Component& root)
{
    for (auto* c = &component; c != nullptr; c = c->getParentComponent())
    {
        if (! c->isVisible())
            return false;
        if (c == &root)
            return true;
    }
    return true;
}

/** Menu items by text, searching sub-menus. */
inline const juce::PopupMenu::Item* menuItem (const juce::PopupMenu& menu, const juce::String& text)
{
    for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
        if (it.getItem().text == text)
            return &it.getItem();
    return nullptr;
}

inline void choose (const juce::PopupMenu& menu, const juce::String& text)
{
    const auto* item = menuItem (menu, text);
    INFO ("menu item " << text);
    REQUIRE (item != nullptr);
    REQUIRE (item->isEnabled);
    REQUIRE (item->action);
    item->action();
}

/** Snapshot directory: GC_SNAPSHOT_DIR when set, otherwise a temporary folder. */
inline juce::File snapshotDirectory()
{
    const auto dir = juce::SystemStats::getEnvironmentVariable ("GC_SNAPSHOT_DIR", {});
    if (dir.isNotEmpty())
        return juce::File (dir);
    return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("gc-wp15-snapshots");
}
} // namespace gc::test
