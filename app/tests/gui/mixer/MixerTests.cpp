// Mixer and ChannelStrip: strip order, mute/solo/volume/pan, leveling
// switches, the mix menu and collapsing.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "../practice/PracticeTestSupport.h"
#include "gc/gui/DisplayNames.h"
#include "gc/gui/mixer/ChannelStrip.h"
#include "gc/gui/mixer/Mixer.h"

using namespace gc;
using namespace gc::test;
using Catch::Matchers::WithinAbs;

namespace
{
const std::vector<StemKind> sixStems { StemKind::vocals, StemKind::drums, StemKind::bass,
                                       StemKind::guitar, StemKind::piano, StemKind::other };
}

TEST_CASE ("Mixer: one strip per stem in practice order, guitar first", "[gui][mixer]")
{
    LoadedSongFixture f (sixStems);
    gc::gui::Mixer mixer (f.app());
    mixer.setSize (900, mixer.preferredHeight (900));

    CHECK (mixer.stripOrder() == f.app().mixer()->practiceOrder());
    CHECK (mixer.stripOrder().front() == StemKind::guitar);
    int lastY = -1;
    for (auto kind : mixer.stripOrder())
    {
        auto* strip = mixer.strip (kind);
        REQUIRE (strip != nullptr);
        CHECK (strip->isVisible());
        CHECK (strip->getY() > lastY);
        CHECK (mixer.getLocalBounds().contains (strip->getBounds()));
        lastY = strip->getY();
    }
}

TEST_CASE ("ChannelStrip: mute, solo, volume and pan edit the mixer", "[gui][mixer]")
{
    LoadedSongFixture f;
    gc::gui::ChannelStrip strip (f.app(), StemKind::vocals);
    strip.setSize (800, gc::gui::ChannelStrip::preferredHeight);
    strip.refresh();

    auto& mute = require<juce::Button> (strip, "mute");
    auto& solo = require<juce::Button> (strip, "solo");
    CHECK (mute.getTooltip() == "Mute");
    CHECK (mute.getTitle() == "Mute Vocals");
    press (mute);
    CHECK ((*f.app().mixer())[StemKind::vocals].isMuted);
    strip.refresh();
    CHECK (mute.getToggleState());
    press (solo);
    CHECK ((*f.app().mixer())[StemKind::vocals].isSoloed);
    strip.refresh();
    CHECK (solo.getToggleState());

    auto& volume = require<juce::Slider> (strip, "volume");
    CHECK_THAT (volume.getMaximum(), WithinAbs (MixerState::maxVolume, 1e-9));
    CHECK (strip.decibels() == "+0.0 dB");
    volume.setValue (0.5, juce::sendNotificationSync);
    CHECK_THAT ((*f.app().mixer())[StemKind::vocals].volume, WithinAbs (0.5, 1e-6));
    strip.refresh();
    CHECK (strip.decibels() == "-6.0 dB");
    volume.setValue (0, juce::sendNotificationSync);
    strip.refresh();
    CHECK (strip.decibels() == juce::String::fromUTF8 ("−∞ dB"));

    auto& pan = require<juce::Slider> (strip, "pan");
    CHECK_THAT (pan.getMinimum(), WithinAbs (-1.0, 1e-9));
    pan.setValue (-0.5, juce::sendNotificationSync);
    CHECK_THAT ((*f.app().mixer())[StemKind::vocals].pan, WithinAbs (-0.5, 1e-6));

    strip.updateMeter();
    CHECK_THAT (strip.meterLevel(), WithinAbs (0, 1e-9)); // stopped
}

TEST_CASE ("Mixer: leveling switches only with a vocals stem", "[gui][mixer]")
{
    LoadedSongFixture f;
    gc::gui::Mixer mixer (f.app());
    mixer.setSize (900, mixer.preferredHeight (900));
    auto& leveling = require<juce::ToggleButton> (mixer, "vocalLeveling");
    auto& stabilize = require<juce::ToggleButton> (mixer, "stabilizeBacking");
    CHECK (leveling.isVisible());
    CHECK (stabilize.isVisible());
    CHECK (leveling.getButtonText() == "Even out vocal volume");
    CHECK (stabilize.getButtonText() == "Steady music during vocals");

    leveling.setToggleState (true, juce::sendNotificationSync);
    CHECK (f.app().mixer()->vocalLeveling);

    LoadedSongFixture noVocals ({ StemKind::drums, StemKind::bass });
    gc::gui::Mixer other (noVocals.app());
    other.setSize (900, other.preferredHeight (900));
    CHECK_FALSE (require<juce::ToggleButton> (other, "vocalLeveling").isVisible());
    CHECK_FALSE (require<juce::ToggleButton> (other, "stabilizeBacking").isVisible());
}

TEST_CASE ("Mixer: the mix menu applies presets and manages saved mixes", "[gui][mixer]")
{
    LoadedSongFixture f;
    gc::gui::Mixer mixer (f.app());
    mixer.setSize (900, mixer.preferredHeight (900));
    auto& title = require<juce::Button> (mixer, "mixMenu");
    CHECK (title.getButtonText() == gc::gui::displayName (PracticePreset::originalMix));

    auto menu = mixer.mixMenu();
    const auto* full = menuItem (menu, gc::gui::displayName (PracticePreset::originalMix));
    REQUIRE (full != nullptr);
    CHECK (full->isTicked);
    // Vocals + instrumental: the guitar presets need 6 stems.
    REQUIRE (menuItem (menu, gc::gui::displayName (PracticePreset::guitarPractice)) != nullptr);
    CHECK_FALSE (menuItem (menu, gc::gui::displayName (PracticePreset::guitarPractice))->isEnabled);
    CHECK (menuItem (menu, "Guitar presets need 6-stem separation") != nullptr);
    CHECK (menuItem (menu, "Manage") == nullptr);

    choose (menu, gc::gui::displayName (PracticePreset::vocalsOnly));
    CHECK (matchingPreset (*f.app().mixer()) == PracticePreset::vocalsOnly);
    CHECK (title.getButtonText() == gc::gui::displayName (PracticePreset::vocalsOnly));

    choose (mixer.mixMenu(), "Save Current Mix");
    REQUIRE (f.current().mixes.size() == 1);
    const auto name = juce::String::fromUTF8 (f.current().mixes[0].name.c_str());
    menu = mixer.mixMenu();
    REQUIRE (menuItem (menu, name) != nullptr);
    CHECK (menuItem (menu, name)->isTicked);
    REQUIRE (menuItem (menu, "Manage") != nullptr);

    f.app().applyPreset (PracticePreset::originalMix);
    choose (mixer.mixMenu(), name);
    CHECK (matchingPreset (*f.app().mixer()) == PracticePreset::vocalsOnly);

    choose (mixer.mixMenu(), "Delete");
    CHECK (f.current().mixes.empty());
}

TEST_CASE ("Mixer: collapses to its header; starts collapsed in focus mode", "[gui][mixer]")
{
    LoadedSongFixture f;
    gc::gui::Mixer mixer (f.app());
    CHECK (mixer.isExpanded());
    const auto open = mixer.preferredHeight (900);
    int notified = 0;
    mixer.onPreferredHeightChanged = [&] { ++notified; };

    press (require<juce::Button> (mixer, "mixerHeader"));
    CHECK_FALSE (mixer.isExpanded());
    CHECK (mixer.preferredHeight (900) < open);
    CHECK (notified > 0);
    mixer.setSize (900, mixer.preferredHeight (900));
    CHECK_FALSE (mixer.strip (StemKind::vocals)->isVisible());

    f.app().setFocusMode (true);
    gc::gui::Mixer focused (f.app());
    CHECK_FALSE (focused.isExpanded());
}

TEST_CASE ("Mixer: the Swift look — badge pull-down, compact rows", "[gui][mixer]")
{
    LoadedSongFixture f (sixStems);
    gc::gui::Mixer mixer (f.app());
    mixer.setSize (900, mixer.preferredHeight (900));
    auto& mix = require<gc::gui::practice::IconButton> (mixer, "mixMenu");
    CHECK (mix.menuIndicator() == gc::gui::practice::IconButton::MenuIndicator::badge);
    // ChannelStrip: 30 pt mute/solo buttons with .padding(.vertical, 1).
    CHECK (gc::gui::ChannelStrip::preferredHeight == 32);
    auto* first = mixer.strip (StemKind::guitar);
    auto* second = mixer.strip (mixer.stripOrder()[1]);
    REQUIRE (first != nullptr);
    REQUIRE (second != nullptr);
    CHECK (second->getY() - first->getBottom() == 12); // VStack(spacing: 12)
}
