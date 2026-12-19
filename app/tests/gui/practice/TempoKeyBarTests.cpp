// TempoKeyBar, MetronomeLights and ChordLane: tempo/key/meter display and
// corrections, metronome and count-in controls, the chord lane.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "PracticeTestSupport.h"
#include "gc/gui/practice/ChordLane.h"
#include "gc/gui/practice/MetronomeLights.h"
#include "gc/gui/practice/TempoKeyBar.h"

using namespace gc;
using namespace gc::test;
using Catch::Matchers::WithinAbs;

TEST_CASE ("TempoKeyBar: empty without an analysis", "[gui][practice][tempo]")
{
    AppFixture f;
    REQUIRE_FALSE (f.app().analysis().has_value());
    gc::gui::TempoKeyBar bar (f.app());
    bar.refresh();
    CHECK (bar.preferredHeight (900) == 0);
    CHECK (bar.tempoText().isEmpty());
}

TEST_CASE ("TempoKeyBar: shows the practice tempo, the original while slowed, meter and key", "[gui][practice][tempo]")
{
    LoadedSongFixture f ({ StemKind::vocals, StemKind::instrumental }, 6, fixtureAnalysis (120));
    gc::gui::TempoKeyBar bar (f.app());
    bar.setSize (900, bar.preferredHeight (900));
    bar.refresh();

    CHECK (bar.preferredHeight (900) > 0);
    CHECK (bar.tempoText() == "120 BPM");
    CHECK (bar.originalText().isEmpty());
    CHECK (require<juce::Button> (bar, "meter").getButtonText() == "4/4");
    CHECK (require<juce::Button> (bar, "key").getButtonText() == "A minor");

    f.app().setRate (0.5f);
    f.app().setPitch (2);
    bar.refresh();
    CHECK (bar.tempoText() == "60 BPM");
    CHECK (bar.originalText() == "Original 120");
    CHECK (require<juce::Button> (bar, "key").getButtonText() == juce::String::fromUTF8 ("Am → Bm"));
}

TEST_CASE ("TempoKeyBar: wraps into two rows when narrow", "[gui][practice][tempo]")
{
    LoadedSongFixture f ({ StemKind::vocals, StemKind::instrumental }, 6, fixtureAnalysis());
    gc::gui::TempoKeyBar bar (f.app());
    bar.refresh();
    const auto wide = bar.preferredHeight (1200);
    const auto narrow = bar.preferredHeight (420);
    CHECK (narrow > wide);

    bar.setSize (420, narrow);
    const auto& metronome = require<juce::Component> (bar, "metronome");
    const auto& tempoMenu = require<juce::Component> (bar, "tempoMenu");
    CHECK (metronome.getY() > tempoMenu.getBottom() - 1);
    for (auto* child : bar.getChildren())
        if (child->isVisible())
            CHECK (bar.getLocalBounds().contains (child->getBounds()));
}

TEST_CASE ("TempoKeyBar: the tempo menu corrects tempo and grid", "[gui][practice][tempo]")
{
    LoadedSongFixture f ({ StemKind::vocals, StemKind::instrumental }, 6, fixtureAnalysis (120));
    gc::gui::TempoKeyBar bar (f.app());
    bar.refresh();

    auto menu = bar.tempoMenu();
    // No detected beats: no "Follow tempo changes".
    CHECK (menuItem (menu, "Follow tempo changes") == nullptr);
    REQUIRE (menuItem (menu, "Reset to Detected") != nullptr);
    CHECK_FALSE (menuItem (menu, "Reset to Detected")->isEnabled);
    CHECK (menuItem (menu, "Analyse Again") != nullptr);
    CHECK (menuItem (menu, "Set Beat 1 at Playhead") != nullptr);

    choose (menu, "Half Tempo");
    CHECK_THAT (f.app().analysis()->bpm(), WithinAbs (60, 1e-9));
    choose (bar.tempoMenu(), "+1 BPM");
    CHECK_THAT (f.app().analysis()->bpm(), WithinAbs (61, 1e-9));
    choose (bar.tempoMenu(), juce::String::fromUTF8 ("−1 BPM"));
    CHECK_THAT (f.app().analysis()->bpm(), WithinAbs (60, 1e-9));
    choose (bar.tempoMenu(), "Double Tempo");
    CHECK_THAT (f.app().analysis()->bpm(), WithinAbs (120, 1e-9));
    // Back at the detected tempo: no correction left (SongAnalysis.setFixedTempo).
    CHECK_FALSE (menuItem (bar.tempoMenu(), "Reset to Detected")->isEnabled);
    choose (bar.tempoMenu(), "Half Tempo");

    menu = bar.tempoMenu();
    CHECK (menuItem (menu, "Reset to Detected")->isEnabled);
    choose (menu, "Reset to Detected");
    CHECK_FALSE (f.app().analysis()->bpmOverride.has_value());

    auto withBeats = fixtureAnalysis (120);
    withBeats.detectedBeats = std::vector<double> { 0.0, 0.5, 1.0, 1.5, 2.0, 2.5, 3.0 };
    f.app().updateAnalysis ([&] (SongAnalysis& a) { a.detectedBeats = withBeats.detectedBeats; });
    menu = bar.tempoMenu();
    REQUIRE (menuItem (menu, "Follow tempo changes") != nullptr);
    const auto following = f.app().analysis()->followsTempoChanges();
    CHECK (menuItem (menu, "Follow tempo changes")->isTicked == following);
    choose (menu, "Follow tempo changes");
    CHECK (f.app().analysis()->followsTempoChanges() != following);
}

TEST_CASE ("TempoKeyBar: the meter and key menus set overrides", "[gui][practice][tempo]")
{
    LoadedSongFixture f ({ StemKind::vocals, StemKind::instrumental }, 6, fixtureAnalysis());
    gc::gui::TempoKeyBar bar (f.app());
    bar.refresh();

    auto meters = bar.meterMenu();
    REQUIRE (menuItem (meters, "Automatic (4/4)") != nullptr);
    CHECK (menuItem (meters, "Automatic (4/4)")->isTicked);
    choose (meters, "3/4");
    CHECK (f.app().analysis()->meterOverride == Meter::threeFour);
    bar.refresh();
    CHECK (require<juce::Button> (bar, "meter").getButtonText() == "3/4");
    CHECK (menuItem (bar.meterMenu(), "3/4")->isTicked);
    choose (bar.meterMenu(), "Automatic (4/4)");
    CHECK_FALSE (f.app().analysis()->meterOverride.has_value());

    auto keys = bar.keyMenu();
    int count = 0;
    for (juce::PopupMenu::MenuItemIterator it (keys); it.next();)
        if (it.getItem().itemID != 0 || it.getItem().action)
            ++count;
    CHECK (count == 24);
    CHECK (menuItem (keys, "A minor")->isTicked);
    choose (keys, "C major");
    CHECK (f.app().analysis()->key() == MusicalKey (0, false));
}

TEST_CASE ("TempoKeyBar: metronome, click volume and count-in controls", "[gui][practice][tempo]")
{
    LoadedSongFixture f ({ StemKind::vocals, StemKind::instrumental }, 6, fixtureAnalysis());
    gc::gui::TempoKeyBar bar (f.app());
    bar.refresh();

    auto& metronome = require<juce::Button> (bar, "metronome");
    CHECK_FALSE (metronome.getToggleState());
    press (metronome);
    CHECK (f.app().practice().metronome);
    bar.refresh();
    CHECK (metronome.getToggleState());
    CHECK (metronome.getTooltip() == "Metronome on the beat grid (K)");

    auto& volume = require<juce::Slider> (bar, "clickVolume");
    volume.setValue (0.25, juce::sendNotificationSync);
    CHECK_THAT (f.app().practice().clickVolume, WithinAbs (0.25, 1e-6));

    auto& countIn = require<juce::ComboBox> (bar, "countIn");
    CHECK (countIn.getNumItems() == 3);
    CHECK (countIn.getText() == "No count-in");
    countIn.setSelectedItemIndex (2, juce::sendNotificationSync);
    CHECK (f.app().practice().countInBars == 2);
    bar.refresh();
    CHECK (countIn.getText() == "Count-in 2 bars");

    CHECK (require<juce::Button> (bar, "tap").getTooltip() == "Tap along to set the tempo (T)");
}

TEST_CASE ("MetronomeLights: one light per beat of the bar", "[gui][practice][tempo]")
{
    LoadedSongFixture f ({ StemKind::vocals, StemKind::instrumental }, 6, fixtureAnalysis());
    gc::gui::MetronomeLights lights (f.app());
    CHECK (lights.lightCount() == 4);
    CHECK_FALSE (lights.activeNumber().has_value()); // stopped
    f.app().updateAnalysis ([] (SongAnalysis& a) { a.meterOverride = Meter::seven322; });
    CHECK (lights.lightCount() == 7);
    CHECK (lights.idealWidth() > 7 * 19);

    AppFixture empty;
    gc::gui::MetronomeLights none (empty.app());
    CHECK (none.lightCount() == 0);
}

TEST_CASE ("ChordLane: a click jumps to the start of that chord", "[gui][practice][tempo]")
{
    LoadedSongFixture f ({ StemKind::vocals, StemKind::instrumental }, 6, fixtureAnalysis());
    gc::gui::ChordLane lane (f.app());
    lane.setSize (600, 28);
    CHECK_FALSE (lane.showsProgress());

    drag (lane, { 300, 14 }, { 300, 14 }); // 3 s, inside F (2…4 s)
    CHECK_THAT (f.app().currentTime(), WithinAbs (2.0, 0.02));
    CHECK (lane.getTooltip() == juce::String::fromUTF8 ("≈ indicates an uncertain chord. Click to jump."));
}

TEST_CASE ("ChordLane: shows progress while the analysis runs", "[gui][practice][tempo]")
{
    AppFixture f;
    const auto song = f.addSeparatedSong ({ StemKind::vocals, StemKind::drums });
    f.app().loadPlayer (song);
    REQUIRE (f.app().analysisInProgress());
    gc::gui::ChordLane lane (f.app());
    CHECK (lane.showsProgress());
    f.executor.drain();
    CHECK_FALSE (lane.showsProgress());
}

TEST_CASE ("TempoKeyBar: menus look like the Swift ones", "[gui][practice][tempo]")
{
    // Tempo corrections and the time signature are borderless menus with a
    // chevron in the tint; the key is a bordered pull-down with the badge.
    LoadedSongFixture f ({ StemKind::vocals, StemKind::instrumental }, 6, fixtureAnalysis (120));
    gc::gui::TempoKeyBar bar (f.app());
    bar.setSize (900, 40);
    bar.refresh();
    using Indicator = gc::gui::practice::IconButton::MenuIndicator;
    auto& tempoMenu = require<gc::gui::practice::IconButton> (bar, "tempoMenu");
    auto& meter = require<gc::gui::practice::IconButton> (bar, "meter");
    auto& key = require<gc::gui::practice::IconButton> (bar, "key");
    CHECK (tempoMenu.menuIndicator() == Indicator::chevron);
    CHECK (tempoMenu.tintId() == gc::gui::accentColourId);
    CHECK (meter.menuIndicator() == Indicator::chevron);
    CHECK (meter.tintId() == gc::gui::accentColourId);
    CHECK (key.menuIndicator() == Indicator::badge);
    // The key's "music.quarternote.3" stands before the pop-up, not inside it.
    CHECK (key.getHeight() <= 24);
    CHECK (key.getX() > tempoMenu.getRight());
}

TEST_CASE ("TempoKeyBar: wrapped, the key pop-up fills the first row", "[gui][practice][tempo]")
{
    LoadedSongFixture f ({ StemKind::vocals, StemKind::instrumental }, 6, fixtureAnalysis (120));
    gc::gui::TempoKeyBar bar (f.app());
    bar.setSize (520, bar.preferredHeight (520));
    bar.refresh();
    auto& key = require<gc::gui::practice::IconButton> (bar, "key");
    auto& meter = require<juce::Component> (bar, "meter");
    CHECK (bar.preferredHeight (520) > 40); // two rows
    CHECK (key.getX() > meter.getRight());
    CHECK (key.getX() - meter.getRight() < 50); // the glyph sits between them
    CHECK (key.getRight() >= bar.getWidth() - 1);
}
