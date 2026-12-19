// TransportBar: play/pause/stop, position and scrubbing, master volume, the
// speed badge, recording enablement and the command integration.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "../practice/PracticeTestSupport.h"
#include "gc/gui/AppControllerCommands.h"
#include "gc/gui/CommandRegistry.h"
#include "gc/gui/mixer/TransportBar.h"
#include "gc/gui/practice/PracticeWidgets.h"
#include "gc/gui/Snapshot.h"
#include "gc/gui/GuitarCompanionApplication.h"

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

namespace
{
/** A studio whose input state and block reason the test sets. */
struct InputStudio final : gc::app::StudioHooks
{
    bool inputOn = false, recording = false;
    std::optional<std::string> reason;
    bool isInputOn() const override { return inputOn; }
    void setInput (bool on) override { inputOn = on; }
    bool isRecording() const override { return recording; }
    std::optional<std::string> recordingBlockReason() const override { return reason; }
    bool isRecordingBlocked() const override { return reason.has_value(); }
};

struct English
{
    English()
    {
        previous = gc::Localization::shared().language();
        gc::Localization::shared().setLanguage ("en");
    }
    ~English() { gc::Localization::shared().setLanguage (previous); }
    juce::String previous;
};
} // namespace

TEST_CASE ("TransportBar: the Input on button shows while the guitar input is on and turns it off", "[gui][transport]")
{
    English english;
    LoadedSongFixture f;
    InputStudio studio;
    f.app().setStudio (&studio);
    gc::gui::TransportBar bar (f.app());
    bar.setSize (900, gc::gui::TransportBar::preferredHeight);
    auto& input = require<juce::Button> (bar, "inputOn");
    CHECK_FALSE (input.isVisible());

    studio.inputOn = true;
    bar.tick(); // the studio has no change broadcast here: the timer notices it
    CHECK (input.isVisible());
    CHECK (input.getButtonText() == "Input on");
    CHECK (input.getTooltip() == "Turn off guitar input and monitoring");
    // Swift: Label("Input on", systemImage: "mic.fill") in orange.
    auto* icon = dynamic_cast<gc::gui::practice::IconButton*> (&input);
    REQUIRE (icon != nullptr);
    CHECK (icon->idealWidth() > icon->getHeight() + 20); // glyph and text
    CHECK (input.getWidth() >= icon->idealWidth());
    CHECK (input.getRight() < require<juce::Slider> (bar, "position").getX());

    press (input);
    CHECK_FALSE (studio.inputOn);
    CHECK_FALSE (input.isVisible());

    // Hidden while recording (Swift: isInputOn && !isRecording).
    studio.inputOn = studio.recording = true;
    bar.tick();
    CHECK_FALSE (input.isVisible());
    f.app().setStudio (nullptr);
}

TEST_CASE ("TransportBar: a recording block reason shows above the bar with Clear Loop for a loop", "[gui][transport]")
{
    English english;
    LoadedSongFixture f;
    InputStudio studio;
    f.app().setStudio (&studio);
    gc::gui::TransportBar bar (f.app());
    bar.setSize (900, bar.getHeight());
    CHECK (bar.getHeight() == gc::gui::TransportBar::preferredHeight);
    CHECK (bar.blockReasonText().isEmpty());

    studio.reason = "Clear the A–B loop to record a take.";
    f.app().setLoop (LoopRegion::make (1.0, 2.0));
    bar.tick();
    CHECK (bar.blockReasonText() == juce::String::fromUTF8 ("Clear the A–B loop to record a take."));
    CHECK (bar.getHeight() > gc::gui::TransportBar::preferredHeight);
    auto& record = require<juce::Button> (bar, "record");
    CHECK_FALSE (record.isEnabled());
    CHECK (record.getTooltip() == juce::String::fromUTF8 ("Clear the A–B loop to record a take."));

    auto& clear = require<juce::Button> (bar, "clearLoop");
    CHECK (clear.isVisible());
    CHECK (clear.getButtonText() == "Clear Loop");
    press (clear);
    CHECK_FALSE (f.app().loop().has_value());

    studio.reason.reset();
    bar.tick();
    CHECK (bar.blockReasonText().isEmpty());
    CHECK (bar.getHeight() == gc::gui::TransportBar::preferredHeight);
    CHECK (record.getTooltip() == "Record a take (R)");
    f.app().setStudio (nullptr);
}

TEST_CASE ("TransportBar snapshots: Input on and the block banner (en/el, light/dark)", "[.][snapshot-transport]")
{
    const auto dir = juce::SystemStats::getEnvironmentVariable ("GC_SNAPSHOT_DIR", {});
    if (dir.isEmpty())
        return;
    if (! gc::Localization::shared().hasTranslations ("el"))
        gc::gui::loadBundledTranslations (gc::Localization::shared());
    const auto previous = gc::Localization::shared().language();
    for (auto* language : { "en", "el" })
    {
        gc::Localization::shared().setLanguage (language);
        LoadedSongFixture f;
        InputStudio studio;
        f.app().setStudio (&studio);
        gc::gui::ThemeController theme;
        gc::gui::TransportBar bar (f.app());
        bar.setSize (900, bar.getHeight());
        studio.inputOn = true;
        studio.reason = gc::Localization::shared().translate (juce::String::fromUTF8 ("Clear the A–B loop to record a take.")).toStdString();
        f.app().setLoop (LoopRegion::make (1.0, 2.0));
        bar.tick();
        bar.setSize (900, bar.getHeight());
        gc::gui::writeThemedSnapshots (bar, theme, juce::File (dir), juce::String ("transport-input-") + language);
        f.app().setStudio (nullptr);
    }
    gc::Localization::shared().setLanguage (previous);
}

TEST_CASE ("TransportBar: Input on renders with the microphone", "[gui][transport][snapshot]")
{
    English english;
    LoadedSongFixture f;
    InputStudio studio;
    studio.inputOn = true;
    f.app().setStudio (&studio);
    {
        gc::gui::TransportBar bar (f.app());
        bar.setSize (900, gc::gui::TransportBar::preferredHeight);
        bar.tick();
        gc::gui::ThemeController theme ([] { return false; });
        const auto files = gc::gui::writeThemedSnapshots (bar, theme, snapshotDirectory(), "transport-input-on");
        CHECK (files.size() == 2);
    }
    f.app().setStudio (nullptr);
}

TEST_CASE ("TransportBar: the speed badge explains itself", "[gui][transport]")
{
    English english;
    LoadedSongFixture f;
    gc::gui::TransportBar bar (f.app());
    bar.setSize (900, gc::gui::TransportBar::preferredHeight);
    // Swift: .help("Playback speed") on the badge at the right end.
    CHECK (bar.tooltipAt ({ bar.getWidth() - 25, bar.getHeight() / 2 }) == "Playback speed");
    CHECK (bar.tooltipAt ({ 5, 5 }).isEmpty());
}

TEST_CASE ("TransportBar: play and stop take the tint like borderless SwiftUI buttons", "[gui][transport]")
{
    LoadedSongFixture f;
    gc::gui::TransportBar bar (f.app());
    bar.setSize (900, gc::gui::TransportBar::preferredHeight);
    CHECK (require<gc::gui::practice::IconButton> (bar, "playPause").tintId() == gc::gui::accentColourId);
    CHECK (require<gc::gui::practice::IconButton> (bar, "stop").tintId() == gc::gui::accentColourId);
    // Record keeps .foregroundStyle(.secondary) until it records.
    CHECK (require<gc::gui::practice::IconButton> (bar, "record").tintId() == gc::gui::secondaryTextColourId);
}
