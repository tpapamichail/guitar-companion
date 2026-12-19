// SpeedControl, PitchControl, LoopControls, SavedLoops and QuickMixBar.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "PracticeTestSupport.h"
#include "gc/gui/DisplayNames.h"
#include "gc/gui/practice/LoopControls.h"
#include "gc/gui/practice/PitchControl.h"
#include "gc/gui/practice/QuickMixBar.h"
#include "gc/gui/practice/SavedLoops.h"
#include "gc/gui/practice/SpeedControl.h"

using namespace gc;
using namespace gc::test;
using Catch::Matchers::WithinAbs;

TEST_CASE ("SpeedControl: the slider snaps to 5 % steps and Reset appears off 100 %", "[gui][practice][controls]")
{
    LoadedSongFixture f;
    gc::gui::SpeedControl speed (f.app());
    speed.setSize (speed.idealWidth(), gc::gui::SpeedControl::preferredHeight);
    speed.refresh();
    CHECK (speed.valueText() == "100%");
    auto& reset = require<juce::Button> (speed, "speedReset");
    CHECK_FALSE (reset.isVisible());

    auto& slider = require<juce::Slider> (speed, "speedSlider");
    CHECK (slider.getMinimum() == 0.5);
    CHECK (slider.getMaximum() == 1.5);
    slider.setValue (0.83, juce::sendNotificationSync);
    CHECK_THAT (f.app().practice().rate, WithinAbs (0.85, 1e-6));
    speed.refresh();
    CHECK (speed.valueText() == "85%");
    CHECK (reset.isVisible());

    press (reset);
    CHECK (f.app().practice().rate == 1.0f);
    speed.refresh();
    CHECK_FALSE (reset.isVisible());
    CHECK (slider.getValue() == 1.0);
}

TEST_CASE ("PitchControl: the stepper moves by semitones within ±12", "[gui][practice][controls]")
{
    LoadedSongFixture f;
    gc::gui::PitchControl pitch (f.app());
    pitch.setSize (pitch.idealWidth(), gc::gui::PitchControl::preferredHeight);
    pitch.refresh();
    CHECK (pitch.valueText() == "0");
    auto& up = require<juce::Button> (pitch, "pitchUp");
    auto& down = require<juce::Button> (pitch, "pitchDown");
    auto& reset = require<juce::Button> (pitch, "pitchReset");
    CHECK_FALSE (reset.isVisible());
    // Swift: a stacked NSStepper and a .link "Reset".
    CHECK (up.getBottom() <= down.getY());
    CHECK (dynamic_cast<gc::gui::practice::IconButton&> (reset).tintId() == gc::gui::linkColourId);

    press (up);
    CHECK (f.app().practice().pitchSemitones == 1.0f);
    pitch.refresh();
    CHECK (pitch.valueText() == "+1");
    CHECK (reset.isVisible());
    press (down);
    press (down);
    pitch.refresh();
    CHECK (pitch.valueText() == "-1");

    f.app().setPitch (12);
    pitch.refresh();
    CHECK_FALSE (up.isEnabled());
    CHECK (down.isEnabled());
    f.app().setPitch (-12);
    pitch.refresh();
    CHECK_FALSE (down.isEnabled());

    press (reset);
    CHECK (f.app().practice().pitchSemitones == 0.0f);
}

TEST_CASE ("LoopControls: A and B at the playhead, save and clear", "[gui][practice][controls]")
{
    LoadedSongFixture f ({ StemKind::vocals, StemKind::instrumental }, 10);
    gc::gui::LoopControls loops (f.app());
    loops.setSize (loops.idealWidth(), gc::gui::LoopControls::preferredHeight);
    loops.refresh();
    CHECK (loops.statusText() == "Drag to loop");
    auto& save = require<juce::Button> (loops, "loopSave");
    auto& clear = require<juce::Button> (loops, "loopClear");
    auto& saved = require<juce::Button> (loops, "savedLoops");
    CHECK_FALSE (save.isVisible());
    CHECK_FALSE (clear.isVisible());
    CHECK_FALSE (saved.isVisible());
    CHECK (require<juce::Button> (loops, "loopA").getTooltip() == "Set loop start at the playhead ( [ )");

    f.app().seek (2.5);
    press (require<juce::Button> (loops, "loopA"));
    REQUIRE (f.app().loop().has_value());
    loops.refresh();
    CHECK (loops.statusText() == juce::String::fromUTF8 ("0:02 – 0:06")); // B defaults to A + 4 s
    f.app().seek (7);
    press (require<juce::Button> (loops, "loopB"));
    loops.refresh();
    CHECK (loops.statusText() == juce::String::fromUTF8 ("0:02 – 0:07"));
    CHECK (save.isVisible());
    CHECK (clear.isVisible());

    press (save);
    CHECK (f.current().loops.size() == 1);
    loops.refresh();
    CHECK (saved.isVisible());
    CHECK (saved.getButtonText() == "1");
    CHECK (saved.getTooltip() == "Saved Loops");

    press (clear);
    CHECK_FALSE (f.app().loop().has_value());
    loops.refresh();
    CHECK (loops.statusText() == "Drag to loop");
    CHECK (saved.isVisible());
    // Every visible control fits.
    loops.setSize (loops.idealWidth(), gc::gui::LoopControls::preferredHeight);
    for (auto* child : loops.getChildren())
        if (child->isVisible())
            CHECK (loops.getLocalBounds().contains (child->getBounds()));
}

TEST_CASE ("SavedLoops: activate, rename in place and delete", "[gui][practice][controls]")
{
    LoadedSongFixture f ({ StemKind::vocals, StemKind::instrumental }, 10);
    f.app().setLoop (loop (1, 3));
    f.app().saveCurrentLoop();
    f.app().setLoop (loop (4, 8));
    f.app().saveCurrentLoop();
    f.app().setLoop (std::nullopt);
    REQUIRE (f.current().loops.size() == 2);

    gc::gui::SavedLoops list (f.app());
    list.setSize (380, list.preferredHeight());
    list.refresh();
    CHECK (list.rowCount() == 2);
    CHECK (list.preferredHeight() >= 2 * gc::gui::SavedLoops::rowHeight);

    press (require<juce::Button> (list, "savedLoop.1.activate"));
    CHECK (f.app().loop() == loop (4, 8));

    press (require<juce::Button> (list, "savedLoop.0.rename"));
    auto& editor = require<juce::TextEditor> (list, "savedLoop.0.name");
    CHECK (editor.isVisible());
    CHECK (editor.getText().toStdString() == f.current().loops[0].name);
    editor.setText ("Intro riff");
    REQUIRE (editor.onReturnKey);
    editor.onReturnKey();
    CHECK (f.current().loops[0].name == "Intro riff");
    list.refresh();
    CHECK (require<juce::Button> (list, "savedLoop.0.activate").getButtonText() == "Intro riff");
    const auto* closed = find<juce::TextEditor> (list, "savedLoop.0.name");
    CHECK ((closed == nullptr || ! closed->isVisible()));

    press (require<juce::Button> (list, "savedLoop.1.delete"));
    CHECK (f.current().loops.size() == 1);
    list.refresh();
    CHECK (list.rowCount() == 1);
}

TEST_CASE ("QuickMixBar: the mixes the stems allow, with the current one selected", "[gui][practice][controls]")
{
    LoadedSongFixture f;
    gc::gui::QuickMixBar bar (f.app());
    bar.setSize (600, bar.preferredHeight());
    bar.refresh();
    CHECK (bar.presets()
           == std::vector<PracticePreset> { PracticePreset::originalMix, PracticePreset::withoutVocals, PracticePreset::vocalsOnly });
    REQUIRE (bar.button (PracticePreset::originalMix) != nullptr);
    CHECK (bar.button (PracticePreset::originalMix)->getButtonText() == "Full mix");
    CHECK (bar.button (PracticePreset::originalMix)->getToggleState());
    CHECK_FALSE (bar.button (PracticePreset::vocalsOnly)->getToggleState());

    press (*bar.button (PracticePreset::vocalsOnly));
    CHECK (matchingPreset (*f.app().mixer()) == PracticePreset::vocalsOnly);
    bar.refresh();
    CHECK (bar.button (PracticePreset::vocalsOnly)->getToggleState());
    CHECK_FALSE (bar.button (PracticePreset::originalMix)->getToggleState());
    // Equal widths across the bar.
    CHECK (bar.button (PracticePreset::originalMix)->getWidth() == bar.button (PracticePreset::vocalsOnly)->getWidth());
}

TEST_CASE ("QuickMixBar: guitar mixes with a guitar stem; taller in focus mode", "[gui][practice][controls]")
{
    LoadedSongFixture f ({ StemKind::vocals, StemKind::drums, StemKind::bass, StemKind::guitar, StemKind::piano, StemKind::other });
    gc::gui::QuickMixBar bar (f.app());
    bar.refresh();
    CHECK (bar.presets()
           == std::vector<PracticePreset> { PracticePreset::originalMix, PracticePreset::guitarPractice, PracticePreset::guitarSolo });
    CHECK (bar.button (PracticePreset::guitarPractice)->getButtonText() == "No guitar");
    const auto normal = bar.preferredHeight();
    f.app().setFocusMode (true);
    CHECK (bar.preferredHeight() > normal);
}
