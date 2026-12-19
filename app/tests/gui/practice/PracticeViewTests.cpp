// PracticeView: composition, live updates from the controller, the practice
// display mount point and the responsive layout.
#include <catch2/catch_test_macros.hpp>

#include "PracticeTestSupport.h"
#include "gc/gui/practice/PracticeView.h"

using namespace gc;
using namespace gc::test;

TEST_CASE ("PracticeView: shows every practice control of the loaded song", "[gui][practice][view]")
{
    LoadedSongFixture f ({ StemKind::vocals, StemKind::instrumental }, 6, fixtureAnalysis());
    gc::gui::PracticeView view (f.app());
    view.setSize (900, view.preferredHeight (900));

    for (const auto* id : { "quickMixBar", "waveform", "chordLane", "tempoKeyBar", "speedControl", "pitchControl", "loopControls" })
    {
        INFO (id);
        const auto& child = require<juce::Component> (view, id);
        CHECK (child.isVisible());
        CHECK (view.getLocalBounds().contains (child.getBounds()));
        CHECK (child.getHeight() > 0);
    }
    const auto& waveform = require<juce::Component> (view, "waveform");
    CHECK (waveform.getHeight() == 116);
    CHECK (require<juce::Component> (view, "quickMixBar").getBottom() < waveform.getY());
    CHECK (waveform.getBottom() <= require<juce::Component> (view, "chordLane").getY());
    CHECK (require<juce::Component> (view, "chordLane").getBottom() <= require<juce::Component> (view, "tempoKeyBar").getY());
}

TEST_CASE ("PracticeView: follows controller changes without being told", "[gui][practice][view]")
{
    LoadedSongFixture f;
    gc::gui::PracticeView view (f.app());
    view.setSize (900, view.preferredHeight (900));
    auto& reset = require<juce::Button> (view, "speedReset");
    CHECK_FALSE (reset.isVisible());

    f.app().setRate (0.75f);
    CHECK (reset.isVisible());
    CHECK (require<gc::gui::SpeedControl> (view, "speedControl").valueText() == "75%");
}

TEST_CASE ("PracticeView: grows when the analysis arrives and in focus mode", "[gui][practice][view]")
{
    AppFixture f;
    const auto song = f.addSeparatedSong ({ StemKind::vocals, StemKind::drums, StemKind::bass, StemKind::other });
    f.app().loadPlayer (song);
    REQUIRE (f.app().analysisInProgress());

    gc::gui::PracticeView view (f.app());
    int notified = 0;
    view.onPreferredHeightChanged = [&] { ++notified; };
    view.setSize (900, view.preferredHeight (900));
    // Analysing: the chord lane shows progress, the tempo bar is empty.
    CHECK (require<juce::Component> (view, "chordLane").isVisible());
    CHECK_FALSE (require<juce::Component> (view, "tempoKeyBar").isVisible());
    const auto before = view.preferredHeight (900);

    f.executor.drain();
    REQUIRE (f.app().analysis().has_value());
    CHECK (view.preferredHeight (900) > before);
    CHECK (notified > 0);

    const auto normal = view.preferredHeight (900);
    f.app().setFocusMode (true);
    CHECK (view.preferredHeight (900) > normal);
    view.setSize (900, view.preferredHeight (900));
    CHECK (require<juce::Component> (view, "waveform").getHeight() == 170);
    CHECK (require<juce::Component> (view, "chordLane").getHeight() == 36);
}

TEST_CASE ("PracticeView: speed, pitch and loops wrap below each other when narrow", "[gui][practice][view]")
{
    LoadedSongFixture f ({ StemKind::vocals, StemKind::instrumental }, 6, fixtureAnalysis());
    gc::gui::PracticeView view (f.app());
    CHECK (view.controlsFitOneRow (900));
    CHECK_FALSE (view.controlsFitOneRow (480));
    CHECK (view.preferredHeight (480) > view.preferredHeight (900));

    view.setSize (480, view.preferredHeight (480));
    const auto& loops = require<juce::Component> (view, "loopControls");
    const auto& speed = require<juce::Component> (view, "speedControl");
    CHECK (loops.getBottom() <= speed.getY());
    for (auto* child : view.getChildren())
        if (child->isVisible())
            CHECK (view.getLocalBounds().contains (child->getBounds()));
}

TEST_CASE ("PracticeView: mounts the practice display above the waveform", "[gui][practice][view]")
{
    LoadedSongFixture f;
    gc::gui::PracticeView view (f.app());
    const auto without = view.preferredHeight (900);

    juce::Component display;
    display.setComponentID ("display");
    view.setDisplayComponent (&display, [] (int) { return 120; });
    CHECK (view.preferredHeight (900) == without + 120 + 12);
    view.setSize (900, view.preferredHeight (900));
    CHECK (display.getParentComponent() == &view);
    CHECK (display.getHeight() == 120);
    CHECK (display.getY() > require<juce::Component> (view, "quickMixBar").getBottom());
    CHECK (display.getBottom() < require<juce::Component> (view, "waveform").getY());

    view.setDisplayComponent (nullptr, {});
    CHECK (display.getParentComponent() == nullptr);
    CHECK (view.preferredHeight (900) == without);
}
