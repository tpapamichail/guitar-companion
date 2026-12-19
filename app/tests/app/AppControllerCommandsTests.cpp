// The AppCommands actions of GuitarCompanionApp.swift on top of AppController:
// command state (enablement) and what each command does.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "AppControllerTestSupport.h"
#include "gc/gui/AppControllerCommands.h"

using namespace gc;
using namespace gc::test;
using Catch::Matchers::WithinAbs;

namespace
{
struct Studio final : app::StudioHooks
{
    bool recording = false, blocked = true;
    int toggles = 0;
    bool isRecording() const override { return recording; }
    bool isRecordingBlocked() const override { return blocked; }
    void toggleRecording() override { ++toggles; }
};
} // namespace

TEST_CASE ("AppControllerCommands: the command state follows the controller", "[app][commands]")
{
    AppFixture f;
    Studio studio;
    f.app().setStudio (&studio);
    gui::AppControllerCommands commands (f.app());
    gc::Localization strings;
    gui::CommandRegistry registry (commands, strings);
    commands.attach (registry);
    REQUIRE (commands.onCommandStateChanged);
    commands.onCommandStateChanged(); // reaches the registry
    int changes = 0;
    commands.onCommandStateChanged = [&] { ++changes; };

    auto state = commands.commandState();
    CHECK_FALSE (state.songLoaded);
    CHECK_FALSE (state.hasLoop);
    CHECK_FALSE (state.hasAnalysis);
    CHECK (state.recordingBlocked);
    CHECK_FALSE (state.canEnterFocusMode);

    auto song = f.addSeparatedSong();
    SongAnalysis analysis;
    analysis.stemsFolder = song.stemsFolder().value();
    analysis.detectedBPM = 120;
    song.analysis = analysis;
    f.app().save (song);
    f.app().loadPlayer (song);
    f.app().setLoop (LoopRegion::make (1, 2));
    studio.blocked = false;
    studio.recording = true;
    f.app().selectSong (song.id);

    state = commands.commandState();
    CHECK (state.songLoaded);
    CHECK (state.hasLoop);
    CHECK (state.hasAnalysis);
    CHECK (state.isRecording);
    CHECK_FALSE (state.recordingBlocked);
    CHECK (state.canEnterFocusMode);
    CHECK (changes > 0);

    f.app().setSidebarSelection (app::SidebarItem::statistics());
    CHECK_FALSE (commands.commandState().canEnterFocusMode);

    // The in-window sheets pause the plain-key shortcuts.
    CHECK_FALSE (commands.commandState().sheetPresented);
    f.app().setEditingInfoID (song.id);
    CHECK (commands.commandState().sheetPresented);
    f.app().setEditingInfoID (std::nullopt);
    f.app().setURLImportPresented (true);
    CHECK (commands.commandState().sheetPresented);
    f.app().setURLImportPresented (false);
    f.app().setEditingLyrics (true);
    CHECK (commands.commandState().sheetPresented);
    f.app().setEditingLyrics (false);
    CHECK_FALSE (commands.commandState().sheetPresented);
    f.app().setStudio (nullptr);
}

TEST_CASE ("AppControllerCommands: playback commands drive the controller", "[app][commands]")
{
    AppFixture f;
    Studio studio;
    f.app().setStudio (&studio);
    gui::AppControllerCommands commands (f.app());
    auto song = f.addSeparatedSong();
    SongAnalysis analysis;
    analysis.stemsFolder = song.stemsFolder().value();
    analysis.detectedBPM = 120;
    song.analysis = analysis;
    f.app().save (song);
    f.app().selectSong (song.id);
    f.app().loadPlayer (song);

    commands.performCommand (gui::playPause);
    CHECK (f.app().isPlaying());
    f.app().seek (3);
    commands.performCommand (gui::back5Seconds);
    CHECK_THAT (f.app().currentTime(), WithinAbs (0, 1e-9));
    commands.performCommand (gui::forward5Seconds);
    CHECK_THAT (f.app().currentTime(), WithinAbs (5, 1e-3));
    commands.performCommand (gui::stop);
    CHECK_FALSE (f.app().isPlaying());

    f.app().seek (1);
    commands.performCommand (gui::setLoopStart);
    CHECK (f.app().loop() == LoopRegion::make (1, 5));
    commands.performCommand (gui::clearLoop);
    CHECK_FALSE (f.app().loop().has_value());
    f.app().seek (2);
    commands.performCommand (gui::setLoopEnd);
    CHECK (f.app().loop() == LoopRegion::make (0, 2));

    commands.performCommand (gui::slower);
    CHECK_THAT (f.app().practice().rate, WithinAbs (0.95, 1e-6));
    commands.performCommand (gui::faster);
    commands.performCommand (gui::faster);
    CHECK_THAT (f.app().practice().rate, WithinAbs (1.05, 1e-6));

    commands.performCommand (gui::toggleMetronome);
    CHECK (f.app().practice().metronome);
    commands.performCommand (gui::setBeatOne);
    CHECK (f.app().analysis()->firstBeatOverride.has_value());
    commands.performCommand (gui::tapTempo);

    commands.performCommand (gui::toggleRecording);
    CHECK (studio.toggles == 1);
    commands.performCommand (gui::toggleFocusMode);
    CHECK (f.app().focusMode());
    commands.performCommand (gui::toggleFocusMode);
    CHECK_FALSE (f.app().focusMode());
    commands.performCommand (gui::showGuitarPanel);
    CHECK (f.app().showGuitarPanel());
    // Swift opens (or brings forward) the window; the command never closes it.
    commands.performCommand (gui::showGuitarPanel);
    CHECK (f.app().showGuitarPanel());
    f.app().setStudio (nullptr);
}

TEST_CASE ("AppControllerCommands: file commands open the import sheets and settings", "[app][commands]")
{
    AppFixture f;
    gui::AppControllerCommands commands (f.app());
    std::vector<std::string> opened;
    commands.onImportAudio = [&] { opened.push_back ("audio"); };
    commands.onImportFromWeb = [&] { opened.push_back ("web"); };
    commands.onShowSettings = [&] { opened.push_back ("settings"); };

    commands.performCommand (gui::importAudio);
    commands.performCommand (gui::importFromWeb);
    commands.performCommand (gui::showSettings);

    CHECK (opened == std::vector<std::string> { "audio", "web", "settings" });
    CHECK (f.app().isURLImportPresented());
}
