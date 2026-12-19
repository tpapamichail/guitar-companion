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
/** A message box that behaves like the app's AlertWindow for the keyboard: it
    is modal (keys sent to the main window reach it, nothing behind it) and
    Escape presses its last button. */
class ModalAlerts final : public gui::Dialogs
{
public:
    juce::Component* parent = nullptr;
    int asked = 0;

    void chooseAudioFiles (std::function<void (std::vector<juce::File>)>) override {}
    void chooseSaveFile (const juce::String&, std::function<void (juce::File)>) override {}
    void chooseFolder (const juce::String&, std::function<void (juce::File)>) override {}
    void ask (const juce::String&, const juce::String&, const juce::StringArray& buttons, std::function<void (int)> done) override
    {
        ++asked;
        box = std::make_unique<Box> (buttons.size() - 1, std::move (done));
        box->setBounds (0, 0, 200, 100);
        parent->addAndMakeVisible (*box);
        box->enterModalState (true);
    }

private:
    struct Box final : juce::Component
    {
        Box (int cancel, std::function<void (int)> callback) : cancelIndex (cancel), done (std::move (callback))
        {
            setWantsKeyboardFocus (true);
        }
        bool keyPressed (const juce::KeyPress& key) override
        {
            if (key == juce::KeyPress (juce::KeyPress::escapeKey) && isCurrentlyModal())
            {
                exitModalState (0);
                setVisible (false);
                done (cancelIndex);
            }
            return true; // modal: nothing behind it gets the key
        }
        int cancelIndex;
        std::function<void (int)> done;
    };
    std::unique_ptr<Box> box;
};

/** A studio that may record but cannot open an input (a machine without one):
    starting a take only reports the error. */
struct NoInputStudio final : app::StudioHooks
{
    app::AppController* app = nullptr;
    int attempts = 0;
    bool isRecordingBlocked() const override { return false; }
    void toggleRecording() override
    {
        ++attempts;
        app->showAlert ({ "Cannot Record", "No audio input is available." });
    }
};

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
        env.stateTimeoutMs = 300; // a broken shortcut fails fast here
        return env;
    }

    std::vector<std::string> run() { return run (environment()); }

    std::vector<std::string> run (gui::ShortcutSelfTest::Environment env)
    {
        gui::ShortcutSelfTest test (fixture.app(), *window, audio, std::move (env));
        // Waiting steps time out in real time: give them a little of it.
        const auto start = juce::Time::getMillisecondCounterHiRes();
        while (! test.isFinished() && juce::Time::getMillisecondCounterHiRes() - start < 60'000)
        {
            if (test.advance() > 0)
                juce::Thread::sleep (1);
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

TEST_CASE ("The shortcut self-test waits until its window is active before keys and typing", "[gui][debug]")
{
    // Another app may hold the key window for a moment (the OS activates the
    // test app asynchronously): keys and the text field must wait for it, not
    // race it.
    SelfTestFixture f;
    auto env = f.environment();
    int asked = 0;
    std::vector<int> inactive;
    env.windowActive = [&] {
        ++asked;
        const bool active = asked % 4 == 0; // inactive for three polls at every gate
        if (! active)
            inactive.push_back (asked);
        return active;
    };
    const auto failures = f.run (env);
    CHECK_THAT (failures, Catch::Matchers::IsEmpty());
    CHECK (asked >= 8); // at least two gates: before Space and before typing
}

TEST_CASE ("The shortcut self-test waits for a slow audio clock after Space", "[gui][debug]")
{
    // A busy machine's audio device starts late: the playhead moves only some
    // time after Space started playback. The checks wait for it to move.
    SelfTestFixture f;
    auto env = f.environment();
    env.stateTimeoutMs = 5'000;
    env.clockRuns = [] { return true; };
    int ticks = 0;
    double extra = 0;
    env.playheadTime = [&] {
        if (f.fixture.app().isPlaying() && ++ticks > 6)
            extra += 0.05;
        return f.fixture.app().currentTime() + extra;
    };
    const auto failures = f.run (env);
    CHECK_THAT (failures, Catch::Matchers::IsEmpty());
}

TEST_CASE ("The shortcut self-test gives up when its window never becomes active", "[gui][debug]")
{
    SelfTestFixture f;
    auto env = f.environment();
    env.windowActive = [] { return false; };
    env.activationTimeoutMs = 50;
    gui::ShortcutSelfTest test (f.fixture.app(), *f.window, f.audio, env);
    for (int i = 0; i < 2000 && ! test.isFinished(); ++i)
    {
        if (test.advance() > 0)
            juce::Thread::sleep (5);
        f.fixture.executor.drain();
        f.fixture.app().dispatchNotifications();
    }
    REQUIRE (test.isFinished());
    CHECK (test.failures() == std::vector<std::string> { "The window did not become active" });
}

TEST_CASE ("The shortcut self-test fails when the fixture cannot be imported", "[gui][debug]")
{
    SelfTestFixture f;
    f.audio = f.fixture.root.child ("missing.wav");
    const auto failures = f.run();
    CHECK (failures == std::vector<std::string> { "Import failed" });
}

TEST_CASE ("The shortcut self-test answers a refused take and keeps going (no audio input)", "[gui][debug]")
{
    SelfTestFixture f;
    NoInputStudio studio;
    studio.app = &f.fixture.app();
    f.fixture.app().setStudio (&studio);
    ModalAlerts alerts;
    f.window = std::make_unique<gui::MainWindow> (
        f.registry, std::make_unique<gui::RootComponent> (f.fixture.app(), alerts), [] {});
    alerts.parent = f.window->getContentComponent();
    f.window->setVisible (true);

    const auto failures = f.run();
    CHECK_THAT (failures, Catch::Matchers::IsEmpty());
    CHECK (studio.attempts == 1);
    CHECK (alerts.asked == 1);
    CHECK_FALSE (f.fixture.app().alert().has_value());
    f.window.reset();
    f.fixture.app().setStudio (nullptr);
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
