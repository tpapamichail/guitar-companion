// TransportBar: play/pause/stop, position and scrubbing, master volume, the
// speed badge, recording enablement and the command integration.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "../practice/PracticeTestSupport.h"
#include "gc/gui/AppControllerCommands.h"
#include "gc/gui/CommandRegistry.h"
#include "gc/gui/mixer/TransportBar.h"

using namespace gc;
using namespace gc::test;
using Catch::Matchers::WithinAbs;

TEST_CASE ("TransportBar: play, pause and stop", "[gui][transport]")
{
    LoadedSongFixture f;
    gc::gui::TransportBar bar (f.app());
    bar.setSize (900, gc::gui::TransportBar::preferredHeight);
    auto& play = require<juce::Button> (bar, "playPause");
    CHECK (play.getTitle() == "Play");

    press (play);
    CHECK (f.app().isPlaying());
    CHECK (play.getTitle() == "Pause");
    press (play);
    CHECK_FALSE (f.app().isPlaying());

    press (play);
    press (require<juce::Button> (bar, "stop"));
    CHECK_FALSE (f.app().isPlaying());
    CHECK (play.getTitle() == "Play");
}

TEST_CASE ("TransportBar: times follow the playhead; scrubbing seeks on release", "[gui][transport]")
{
    LoadedSongFixture f;
    gc::gui::TransportBar bar (f.app());
    bar.setSize (900, gc::gui::TransportBar::preferredHeight);
    CHECK (bar.durationText() == "0:06");
    CHECK (bar.currentTimeText() == "0:00");

    f.app().seek (3.2);
    bar.tick();
    CHECK (bar.currentTimeText() == "0:03");
    auto& position = require<juce::Slider> (bar, "position");
    CHECK_THAT (position.getValue(), WithinAbs (3.2, 0.02));

    position.onDragStart();
    position.setValue (4.5, juce::sendNotificationSync);
    CHECK (bar.isScrubbing());
    bar.tick();
    CHECK (bar.currentTimeText() == "0:04");
    CHECK_THAT (f.app().currentTime(), WithinAbs (3.2, 0.02)); // not yet
    position.onDragEnd();
    CHECK_FALSE (bar.isScrubbing());
    CHECK_THAT (f.app().currentTime(), WithinAbs (4.5, 0.02));

    // A click on the track (no drag) seeks at once.
    position.setValue (1.0, juce::sendNotificationSync);
    CHECK_THAT (f.app().currentTime(), WithinAbs (1.0, 0.02));
}

TEST_CASE ("TransportBar: master volume and the speed badge", "[gui][transport]")
{
    LoadedSongFixture f;
    gc::gui::TransportBar bar (f.app());
    auto& master = require<juce::Slider> (bar, "masterVolume");
    master.setValue (0.4, juce::sendNotificationSync);
    CHECK_THAT (f.app().mixer()->masterVolume, WithinAbs (0.4, 1e-6));

    CHECK (bar.rateText() == juce::String::fromUTF8 ("1.00×"));
    f.app().setRate (0.75f);
    CHECK (bar.rateText() == juce::String::fromUTF8 ("0.75×"));
}

TEST_CASE ("TransportBar: recording is disabled while the studio blocks it", "[gui][transport]")
{
    LoadedSongFixture f; // no studio: always blocked
    gc::gui::TransportBar bar (f.app());
    auto& record = require<juce::Button> (bar, "record");
    CHECK_FALSE (record.isEnabled());
    CHECK (record.getTitle() == "Record");

    struct Studio final : app::StudioHooks
    {
        bool recording = false;
        bool isRecordingBlocked() const override { return false; }
        bool isRecording() const override { return recording; }
        void toggleRecording() override { recording = ! recording; }
    } studio;
    f.app().setStudio (&studio);
    bar.refresh();
    CHECK (record.isEnabled());
    CHECK (record.getTooltip() == "Record a take (R)");
    press (record);
    CHECK (studio.recording);
    bar.refresh();
    CHECK (record.getTitle() == "Stop Recording");
    f.app().setStudio (nullptr);
}

TEST_CASE ("TransportBar: with the command registry, buttons run the commands and name their keys", "[gui][transport]")
{
    LoadedSongFixture f;
    gc::gui::AppControllerCommands commands (f.app());
    gc::gui::CommandRegistry registry (commands);
    commands.attach (registry);
    gc::gui::TransportBar bar (f.app(), &registry);

    auto& play = require<juce::Button> (bar, "playPause");
    press (play);
    CHECK (f.app().isPlaying());
    const auto spaceKey = juce::KeyPress (juce::KeyPress::spaceKey).getTextDescriptionWithIcons();
    CHECK (play.getTooltip().contains (spaceKey));
    press (require<juce::Button> (bar, "stop"));
    CHECK_FALSE (f.app().isPlaying());
}
