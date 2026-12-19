// The debug shortcut self-test (DebugAutomation.swift checkShortcuts and
// checkSongList) run against a real app controller, command registry and main
// window: it must pass on the app as wired and name what is broken otherwise.
#include "library/GuiTestSupport.h"
#include "gc/gui/AppControllerCommands.h"
#include "gc/gui/CommandRegistry.h"
#include "gc/gui/MainWindow.h"
#include "gc/gui/ShortcutSelfTest.h"
#include "gc/gui/library/RootComponent.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_container_properties.hpp>

#include <algorithm>

using namespace gc;
using namespace gc::test;

namespace
{
struct SelfTestFixture
{
    AppFixture fixture;
    FakeDialogs dialogs;
    gui::AppControllerCommands handler { fixture.app() };
    gui::CommandRegistry registry { handler };
    std::unique_ptr<gui::MainWindow> window;
    int settingsShown = 0;
    int importRequests = 0;
    juce::File audio = fixture.root.child ("fixture.wav");

    SelfTestFixture()
    {
        handler.attach (registry);
        handler.onShowSettings = [this] { ++settingsShown; };
        handler.onImportAudio = [this] { ++importRequests; };
        writeSignal (audio, 10, stemSignal (StemKind::other));
        window = std::make_unique<gui::MainWindow> (registry, std::make_unique<gui::RootComponent> (fixture.app(), dialogs),
                                                    [] {});
        window->setVisible (true);
    }

    ~SelfTestFixture() { window.reset(); }

    gui::ShortcutSelfTest::Environment environment()
    {
        gui::ShortcutSelfTest::Environment env;
        env.clockRuns = [] { return false; }; // no audio device in tests
        env.settingsShown = [this] { return settingsShown > 0; };
        env.closeSettings = [this] { settingsShown = 0; };
        env.importRequests = [this] { return importRequests; };
        return env;
    }

    std::vector<std::string> run()
    {
        gui::ShortcutSelfTest test (fixture.app(), *window, audio, environment());
        for (int i = 0; i < 2000 && ! test.isFinished(); ++i)
        {
            test.advance();
            fixture.executor.drain();
            fixture.app().dispatchNotifications();
        }
        REQUIRE (test.isFinished());
        return test.failures();
    }
};

bool contains (const std::vector<std::string>& failures, const std::string& text)
{
    return std::find (failures.begin(), failures.end(), text) != failures.end();
}
} // namespace

TEST_CASE ("The shortcut self-test passes against the app's commands and song list", "[gui][debug]")
{
    SelfTestFixture f;
    const auto failures = f.run();
    CHECK_THAT (failures, Catch::Matchers::IsEmpty());

    // It used the real app: two imports, the other song deleted, the player unloaded.
    CHECK (f.fixture.app().songs().size() == 1);
    CHECK_FALSE (f.fixture.app().loadedSongID().has_value());
    CHECK (f.importRequests == 1);
}

TEST_CASE ("The shortcut self-test names a shortcut that does nothing", "[gui][debug]")
{
    SelfTestFixture f;
    f.registry.commandManager().getKeyMappings()->clearAllKeyPresses (gui::playPause);
    f.registry.commandManager().getKeyMappings()->clearAllKeyPresses (gui::toggleMetronome);
    const auto failures = f.run();
    CHECK (contains (failures, "Space did not start playback"));
    CHECK (contains (failures, "Metronome shortcut inactive"));
    CHECK_FALSE (contains (failures, "Speed shortcut inactive"));
}

TEST_CASE ("The shortcut self-test fails when the fixture cannot be imported", "[gui][debug]")
{
    SelfTestFixture f;
    f.audio = f.fixture.root.child ("missing.wav");
    const auto failures = f.run();
    CHECK (failures == std::vector<std::string> { "Import failed" });
}

TEST_CASE ("The shortcut report lists one failure per line", "[gui][debug]")
{
    TempDir dir;
    const auto file = dir.child ("shortcuts.txt");
    REQUIRE (gui::ShortcutSelfTest::writeReport ({ "A failed", "B failed" }, file));
    CHECK (file.loadFileAsString() == "A failed\nB failed");
    REQUIRE (gui::ShortcutSelfTest::writeReport ({}, file));
    CHECK (file.existsAsFile());
    CHECK (file.loadFileAsString().isEmpty());
}
