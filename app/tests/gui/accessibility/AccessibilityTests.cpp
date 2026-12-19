// What a screen reader announces for the painted views and the controls whose
// Swift counterparts carry accessibility labels, values or traits (the Swift
// views' accessibilityLabel/Value/AddTraits are the spec).
#include <catch2/catch_test_macros.hpp>

#include "AccessibilityTestSupport.h"
#include "app/StudioTestSupport.h"
#include "gui/library/GuiTestSupport.h"
#include "gui/lyrics/PracticeFixture.h"
#include "gui/studio/StudioUiTestSupport.h"

#include "gc/gui/library/LibraryViews.h"
#include "gc/gui/library/RootComponent.h"
#include "gc/gui/library/Statistics.h"
#include "gc/gui/lyrics/LyricsReader.h"
#include "gc/gui/practice/ChordGuide.h"
#include "gc/gui/practice/FretDiagram.h"
#include "gc/gui/practice/LoopControls.h"
#include "gc/gui/practice/MetronomeLights.h"
#include "gc/gui/practice/WaveformView.h"
#include "gc/gui/studio/GuitarPanel.h"
#include "gc/gui/studio/StudioWidgets.h"
#include "gc/gui/studio/TakesView.h"

using namespace gc;
using namespace gc::test;
using R = juce::AccessibilityRole;

namespace
{
/** Invokes an accessibility action as a screen reader would. */
bool perform (juce::Component& c, juce::AccessibilityActionType action)
{
    return handler (c).getActions().invoke (action);
}

juce::Component& element (juce::Component& root, const juce::String& id)
{
    auto* found = findDescendant (root, id);
    INFO ("accessible element: " << id);
    REQUIRE (found != nullptr);
    return *found;
}
} // namespace

TEST_CASE ("Accessibility: the input level meter announces its level and clipping", "[gui][accessibility]")
{
    for (const auto* language : { "en", "el" })
    {
        ScopedLanguage scoped (language);
        gui::LevelMeter meter;
        meter.setSize (200, 16);
        OnDesktop desktop (meter);
        meter.setLevel (0.45f, false);
        CHECK (role (meter) == R::progressBar);
        CHECK (title (meter) == gc::tr ("Level"));
        CHECK (value (meter) == "45%");
        meter.setLevel (1.0f, true);
        CHECK (title (meter) == gc::tr ("Clipping"));
        CHECK (value (meter) == "100%");
    }
}

TEST_CASE ("Accessibility: the tuner gauge announces the cents", "[gui][accessibility]")
{
    ScopedLanguage english ("en");
    gui::CentsGauge gauge;
    gauge.setSize (200, 22);
    OnDesktop desktop (gauge);
    gauge.setCents (3.4);
    CHECK (role (gauge) == R::progressBar);
    CHECK (title (gauge) == "Tuner");
    CHECK (value (gauge) == "+3 cents"); // Swift: String(format: "%+.0f cents")
    gauge.setCents (-12.6);
    CHECK (value (gauge) == "-13 cents");

    ScopedLanguage greek ("el");
    CHECK (title (gauge) == gc::tr ("Tuner"));
    CHECK (value (gauge) == gc::tr ("{1} cents", "-13"));
    CHECK (value (gauge) != "-13 cents");
}

TEST_CASE ("Accessibility: a fret diagram is an image with the frets as its value", "[gui][accessibility]")
{
    ScopedLanguage english ("en");
    gui::FretDiagram diagram;
    diagram.setShape (guitarShape (Chord (0, Chord::Quality::major)));
    diagram.setSize (106, 98);
    OnDesktop desktop (diagram);
    CHECK (role (diagram) == R::image);
    CHECK (title (diagram) == "Frets from low E to high E");
    CHECK (value (diagram) == "muted, 3, 2, 0, 1, 0");
}

TEST_CASE ("Accessibility: the visual metronome announces the beat", "[gui][accessibility]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    gui::MetronomeLights lights (f.app());
    lights.setSize (120, 24);
    OnDesktop desktop (lights);
    CHECK (title (lights) == "Visual metronome");
    CHECK_FALSE (lights.activeNumber().has_value()); // stopped: no beat (Swift: empty value)
    CHECK (value (lights).isEmpty());
    CHECK (gui::MetronomeLights::beatText (2, 4) == "Beat 2 of 4");
    ScopedLanguage greek ("el");
    CHECK (gui::MetronomeLights::beatText (2, 4) == juce::String::fromUTF8 ("Χτύπος 2 από 4"));
}

TEST_CASE ("Accessibility: the chord guide announces the Now and Next chords", "[gui][accessibility]")
{
    {
        ScopedLanguage english ("en");
        PracticeFixture f;
        gui::ChordGuideView view (f.app());
        view.setSize (900, view.preferredHeight (900));
        f.app().seek (2.5); // F, then G7
        view.refresh();
        OnDesktop desktop (view);
        auto& now = element (view, "chordGuide.now");
        auto& next = element (view, "chordGuide.next");
        CHECK (role (now) == R::group);
        CHECK (title (now) == "Now");
        CHECK (value (now) == "F");
        CHECK (title (next) == "Next");
        CHECK (value (next) == "G7");
        // The diagrams follow their panels.
        CHECK (title (view.currentDiagram()) == "Frets from low E to high E");
    }
    {
        ScopedLanguage greek ("el");
        PracticeFixture f;
        gui::ChordGuideView view (f.app());
        view.setSize (900, view.preferredHeight (900));
        f.app().seek (2.5);
        view.refresh();
        OnDesktop desktop (view);
        auto& now = element (view, "chordGuide.now");
        CHECK (title (now) == gc::tr ("Now"));
        REQUIRE (view.model().current.reading.has_value());
        CHECK (value (now) == "F, " + *view.model().current.reading);
    }
}

TEST_CASE ("Accessibility: lyric rows are buttons that seek, the sounding one selected", "[gui][accessibility]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    const Lyrics lyrics (fixtureLyrics());
    gui::LyricsReader reader (f.app(), lyrics.lines(), true, false);
    reader.setSize (700, reader.preferredHeight());
    OnDesktop desktop (reader);
    f.app().seek (9);
    reader.refresh();

    auto& row1 = element (reader, "lyrics.row.1");
    auto& row3 = element (reader, "lyrics.row.3");
    CHECK (role (row1) == R::button);
    CHECK (title (row1) == "Every little rhythm has a place to go");
    CHECK (value (row1) == "0:04");
    CHECK (title (row3) == "Turn it up and let the guitar sing");
    CHECK (handler (row3).getCurrentState().isSelected());
    CHECK_FALSE (handler (row1).getCurrentState().isSelected());

    CHECK (perform (row1, juce::AccessibilityActionType::press));
    CHECK (std::abs (f.app().currentTime() - 4) < 1e-9);
}

TEST_CASE ("Accessibility: songbook rows name their chords", "[gui][accessibility]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    const Lyrics lyrics (fixtureLyrics());
    const auto rows = lyrics.songbook (f.app().analysis()->chords, f.app().engine().duration(), 0);
    gui::LyricsReader songbook (f.app(), rows, true, true);
    songbook.setSize (700, songbook.preferredHeight());
    OnDesktop desktop (songbook);
    // An instrumental intro (chords only) comes first.
    CHECK (title (element (songbook, "lyrics.row.0")) == "Instrumental");
    auto& row1 = element (songbook, "lyrics.row.1");
    CHECK (title (row1) == "Down by the river where the lights go low");
    CHECK (description (row1).isNotEmpty()); // the chords over the words
}

TEST_CASE ("Accessibility: the waveform announces the position and exposes the loop handles", "[gui][accessibility]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    gui::WaveformView waveform (f.app());
    waveform.setSize (600, 80);
    OnDesktop desktop (waveform);
    f.app().seek (2);
    CHECK (title (waveform) == "Waveform. Click to seek, drag to set a loop.");
    CHECK (value (waveform) == "0:02 of 0:24");
    CHECK_FALSE (element (waveform, "waveform.loopStart").isVisible());

    f.app().setLoop (loop (4, 8));
    waveform.repaint();
    auto& start = element (waveform, "waveform.loopStart");
    auto& end = element (waveform, "waveform.loopEnd");
    REQUIRE (start.isVisible());
    CHECK (role (start) == R::slider);
    CHECK (title (start) == "Loop start");
    CHECK (value (start) == "0:04");
    CHECK (title (end) == "Loop end");
    CHECK (value (end) == "0:08");
    CHECK (value (waveform) == "0:02 of 0:24, loop 0:04 – 0:08");

    // Moving a handle with the screen reader moves the loop edge.
    auto* ranged = handler (end).getValueInterface();
    REQUIRE (ranged != nullptr);
    ranged->setValue (10);
    REQUIRE (f.app().loop().has_value());
    CHECK (std::abs (f.app().loop()->end() - 10) < 1e-9);
    CHECK (std::abs (f.app().loop()->start() - 4) < 1e-9);
}

TEST_CASE ("Accessibility: the statistics announce tiles, chart and songs", "[gui][accessibility]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    f.recordSessions();
    gui::StatisticsView view (f.app());
    view.setSize (900, 700);
    view.refresh();
    OnDesktop desktop (view);
    auto& week = element (view, "statistics.thisWeek");
    CHECK (title (week) == "This week");
    CHECK (value (week) == gui::formatPracticeDuration (view.stats()->thisWeekSeconds));
    CHECK (title (element (view, "statistics.streak")) == "Streak");
    CHECK (title (element (view, "statistics.allTime")) == "All time");

    auto& chart = element (view, "statistics.chart");
    CHECK (role (chart) == R::image);
    CHECK (title (chart) == "Last 7 days");
    CHECK (juce::StringArray::fromTokens (value (chart), ",", {}).size() == 7);
    CHECK (value (chart).contains ("25 min"));

    auto& song = element (view, "statistics.song.0");
    CHECK (title (song) == "Funk Practice");
    CHECK (value (song) == gui::formatPracticeDuration (view.stats()->topSongs[0].seconds));
}

TEST_CASE ("Accessibility: the amp knobs are named sliders with their value text; the tone is selected", "[gui][accessibility]")
{
    for (const auto* language : { "en", "el" })
    {
        ScopedLanguage scoped (language);
        StudioFixture f;
        gui::GuitarPanel panel (*f.studio);
        panel.setSize (400, panel.preferredHeight());
        OnDesktop desktop (panel);

        auto& gain = child<juce::Slider> (panel, "knob.gain");
        CHECK (title (gain) == gc::tr ("Gain"));
        CHECK (value (gain) == child<juce::Label> (panel, "value.gain").getText());
        auto& drive = child<juce::Slider> (panel, "knob.drive");
        CHECK (title (drive) == gc::tr ("Drive"));
        CHECK (value (drive) == child<juce::Label> (panel, "value.drive").getText());

        f.studio->applyTone (RigSettings::Preset::crunch);
        auto& crunch = child<juce::Button> (panel, "tone.crunch");
        auto& clean = child<juce::Button> (panel, "tone.clean");
        CHECK (title (crunch) == gc::tr ("Crunch"));
        CHECK (handler (crunch).getCurrentState().isChecked());
        CHECK_FALSE (handler (clean).getCurrentState().isChecked());

        CHECK (title (child<juce::ComboBox> (panel, "device")) == gc::tr ("Device"));
        CHECK (title (child<juce::Button> (panel, "nudgeDown")) == gc::tr ("{1}: decrease", gc::tr ("Latency correction")));
        CHECK (title (child<juce::Button> (panel, "nudgeUp")) == gc::tr ("{1}: increase", gc::tr ("Latency correction")));
        CHECK (title (child<gui::LevelMeter> (panel, "meter")) == gc::tr ("Level"));
    }
}

TEST_CASE ("Accessibility: take controls are named like the Swift take rows", "[gui][accessibility]")
{
    ScopedLanguage english ("en");
    StudioFixture f;
    const auto song = f.loadedSong();
    Take take;
    take.id = Uuid::random();
    take.name = "Take 1";
    take.fileName = LibraryManager::relativeTakePath (take.id);
    take.date = Date::now();
    take.start = 1;
    take.end = 5;
    take.rate = 1;
    writeSignal (f.paths.songDirectory (song.id).getChildFile (take.fileName), 6, [] (int) { return 0.0f; });
    auto current = *f.app().song (song.id);
    current.takes.push_back (take);
    f.app().save (current);
    f.executor.drain();

    gui::TakesView view (f.app(), *f.studio, song.id);
    view.setExpanded (true);
    view.setSize (720, view.preferredHeight());
    OnDesktop desktop (view);
    const auto id = juce::String (take.id.lowerString());
    auto& mute = child<juce::Button> (view, "takeMute." + id);
    CHECK (title (mute) == "Mute");
    CHECK (title (child<juce::Slider> (view, "takeVolume." + id)) == "Take volume");
    CHECK (value (child<juce::Slider> (view, "takeVolume." + id)) == "100%");
    CHECK (title (child<juce::Button> (view, "takeMenu." + id)) == "Take options");
    click (mute);
    f.executor.drain();
    CHECK (title (child<juce::Button> (view, "takeMute." + id)) == "Unmute");
}

TEST_CASE ("Accessibility: icon-only buttons are named by their help text", "[gui][accessibility]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    gui::LoopControls controls (f.app());
    controls.setSize (400, 30);
    f.app().setLoop (loop (2, 6));
    OnDesktop desktop (controls);
    CHECK (title (child<juce::Button> (controls, "loopSave")) == "Save loop");
    CHECK (title (child<juce::Button> (controls, "loopClear")) == "Clear loop");
}

TEST_CASE ("Accessibility: song rows and the song header read like the Swift library", "[gui][accessibility]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    f.app().toggleFavorite (*f.app().song (f.song.id));
    f.executor.drain();
    FakeDialogs dialogs;
    gui::RootComponent root (f.app(), dialogs);
    f.app().selectSong (f.song.id);
    f.executor.drain();
    OnDesktop desktop (root);

    // A ListBox row's accessible title is the model's name for the row.
    auto& list = root.songList().listBox();
    REQUIRE (list.getListBoxModel() != nullptr);
    CHECK (list.getListBoxModel()->getNameForRow (0) == "Funk Practice, Test Band, Favorite, 0:24, Vocals, Instrumental");

    CHECK (title (child<juce::Button> (root, "detail.favorite")) == "Remove from Favorites");
    CHECK (title (child<juce::Button> (root, "detail.options")) == "Song options");
    CHECK (title (child<juce::Button> (root, "songs.sort")) == "Sort");
    CHECK (title (root.songList().searchField()) == "Title, artist or album");
}
