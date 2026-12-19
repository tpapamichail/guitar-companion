// App wiring: the views mounted in the library shell (ViewSlots), the
// instance rule for plug-in scan children and debug runs, the worker factory.
#include "../hosting/HostingTestSupport.h"
#include "../hosting/TestAudioDevice.h"
#include "practice/PracticeTestSupport.h"
#include "gc/gui/AppControllerCommands.h"
#include "gc/gui/AppWiring.h"
#include "gc/gui/CommandRegistry.h"
#include "gc/gui/DebugFlags.h"
#include "gc/gui/platform/MicrophonePermission.h"
#include "gc/gui/library/Statistics.h"
#include "gc/gui/lyrics/LyricsEditor.h"
#include "gc/gui/lyrics/PracticeDisplay.h"
#include "gc/gui/mixer/Mixer.h"
#include "gc/gui/mixer/TransportBar.h"
#include "gc/gui/practice/PracticeView.h"
#include "gc/gui/studio/StudioRuntime.h"
#include "gc/gui/studio/TakesView.h"
#include "gc/hosting/PluginScanProcess.h"

#include <catch2/catch_test_macros.hpp>

#include <optional>

TEST_CASE ("Scan children and debug runs may start next to the running app", "[gui][wiring]")
{
    using gc::gui::allowsAnotherInstance;
    CHECK_FALSE (allowsAnotherInstance ({}));
    CHECK_FALSE (allowsAnotherInstance ({ "-NSDocumentRevisionsDebugMode", "YES" }));
    CHECK (allowsAnotherInstance ({ gc::hosting::PluginScanProcess::flag, "VST3", "/x.vst3", "/tmp/r.xml" }));
    CHECK (allowsAnotherInstance ({ "-GCDebugRoot", "/tmp/lib" }));
    CHECK (allowsAnotherInstance ({ "--gc-debug-snapshot-dir=/tmp/shots" }));
}

TEST_CASE ("Without a configured interpreter the worker factory gives no connection", "[gui][wiring]")
{
    // The test binary has no worker-python.txt and no packaged runtime; the
    // environment override may be set on developer machines, so only check
    // that the factory runs.
    const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("gc-wiring-paths");
    auto factory = gc::gui::makeWorkerFactory (gc::AppPaths (root));
    REQUIRE (factory != nullptr);
    if (juce::SystemStats::getEnvironmentVariable ("GC_WORKER_PYTHON", {}).isEmpty())
        CHECK (factory ({}) == nullptr);
}

namespace
{
template <typename T>
T* descendant (juce::Component& root)
{
    if (auto* match = dynamic_cast<T*> (&root))
        return match;
    for (auto* child : root.getChildren())
        if (auto* found = descendant<T> (*child))
            return found;
    return nullptr;
}

/** A loaded song with the studio runtime on the manual test device. */
struct WiredFixture : gc::test::LoadedSongFixture
{
    gc::persist::SettingsStore settings { root.child ("settings.json") };
    gc::gui::AppControllerCommands handler { app() };
    gc::gui::CommandRegistry registry { handler };
    std::unique_ptr<gc::gui::StudioRuntime> runtime;
    int settingsShown = 0;

    WiredFixture()
    {
        handler.attach (registry);
        gc::gui::StudioRuntimeOptions options;
        options.deviceTypes = gc::test::manualDeviceTypes();
        options.pluginScanner = gc::test::pluginScanner();
        options.studio.temporaryDirectory = root.child ("tmp");
        runtime = std::make_unique<gc::gui::StudioRuntime> (app(), settings, executor, &registry, std::move (options));
    }
    ~WiredFixture() { runtime.reset(); }

    gc::gui::ViewSlots slots() { return gc::gui::makeAppViewSlots (&registry, runtime.get(), [this] { ++settingsShown; }); }
};
} // namespace

TEST_CASE ("The app's view slots mount the practice view with its display, the mixer and the takes", "[gui][wiring]")
{
    WiredFixture f;
    const auto slots = f.slots();
    REQUIRE (slots.practice);
    REQUIRE (slots.mixer);
    REQUIRE (slots.takes);

    auto practice = slots.practice (f.app(), f.song.id);
    REQUIRE (practice != nullptr);
    auto* view = descendant<gc::gui::PracticeView> (*practice);
    REQUIRE (view != nullptr);
    auto* display = descendant<gc::gui::PracticeDisplay> (*practice);
    REQUIRE (display != nullptr);
    CHECK (display->getParentComponent() == view); // WP16's display inside WP15's view
    // The slot sizes itself from the view's preferred height for the width the host gives it.
    practice->setSize (900, practice->getHeight());
    CHECK (practice->getHeight() == view->preferredHeight (900));
    CHECK (view->getBounds() == practice->getLocalBounds());

    auto mixer = slots.mixer (f.app(), f.song.id);
    REQUIRE (mixer != nullptr);
    auto* mixerView = descendant<gc::gui::Mixer> (*mixer);
    REQUIRE (mixerView != nullptr);
    mixer->setSize (700, mixer->getHeight());
    CHECK (mixer->getHeight() == mixerView->preferredHeight (700));

    auto takes = slots.takes (f.app(), f.song.id);
    REQUIRE (takes != nullptr);
    auto* takesView = descendant<gc::gui::TakesView> (*takes);
    REQUIRE (takesView != nullptr);
    CHECK (descendant<gc::gui::RecordButton> (*takes) != nullptr);
    takes->setSize (700, takes->getHeight());
    CHECK (takes->getHeight() == takesView->preferredHeight());
}

TEST_CASE ("The app's view slots: transport with commands, statistics, lyrics editor sheet, windows", "[gui][wiring]")
{
    WiredFixture f;
    const auto slots = f.slots();
    REQUIRE (slots.transportBar);
    auto transport = slots.transportBar (f.app());
    REQUIRE (dynamic_cast<gc::gui::TransportBar*> (transport.get()) != nullptr);
    CHECK (transport->getHeight() == gc::gui::TransportBar::preferredHeight);

    REQUIRE (slots.statistics);
    CHECK (dynamic_cast<gc::gui::StatisticsView*> (slots.statistics (f.app()).get()) != nullptr);

    // The lyrics editor is the shell's sheet; the practice display does not open a window of its own.
    REQUIRE (slots.lyricsEditor);
    CHECK (dynamic_cast<gc::gui::LyricsEditor*> (slots.lyricsEditor (f.app(), f.song.id).get()) != nullptr);
    auto practice = slots.practice (f.app(), f.song.id);
    f.app().setEditingLyrics (true);
    auto* display = descendant<gc::gui::PracticeDisplay> (*practice);
    REQUIRE (display != nullptr);
    CHECK (display->editorWindow() == nullptr);
    f.app().setEditingLyrics (false);

    REQUIRE (slots.showSettings);
    slots.showSettings();
    CHECK (f.settingsShown == 1);
    REQUIRE (slots.showGuitarWindow);
    slots.showGuitarWindow();
    CHECK (f.app().showGuitarPanel());
    REQUIRE (f.runtime->guitarWindow() != nullptr);
    CHECK (f.runtime->guitarWindow()->isVisible());
}

TEST_CASE ("Without the studio there is no takes slot (the shell shows a placeholder)", "[gui][wiring]")
{
    gc::test::LoadedSongFixture f;
    const auto slots = gc::gui::makeAppViewSlots (nullptr, nullptr, {});
    CHECK_FALSE (slots.takes);
    CHECK (slots.practice);
    CHECK_FALSE (slots.showGuitarWindow);
}

#if GC_DEBUG_AUTOMATION
TEST_CASE ("Unattended debug runs never raise the microphone prompt", "[gui][wiring][microphone]")
{
    // The system prompt takes the key window from the shortcut self-test and
    // the walkthrough: every later shortcut then misses the app.
    using gc::gui::platform::MicrophoneAuthorization;
    int prompts = 0;
    gc::gui::platform::MicrophoneAccessSystem system {
        [] { return MicrophoneAuthorization::notDetermined; },
        [&prompts] (std::function<void (bool)>) { ++prompts; },
        [] (std::function<void()> work) { work(); },
    };
    const auto flagsFor = [] (const juce::StringArray& arguments) {
        return gc::gui::DebugFlags::parse (arguments, juce::File::getSpecialLocation (juce::File::tempDirectory));
    };

    for (const auto& arguments : { juce::StringArray { "--gc-debug-root", "lib", "--gc-debug-shortcut-test", "a.wav" },
                                   juce::StringArray { "--gc-debug-root", "lib", "--gc-debug-import", "a.wav" },
                                   juce::StringArray { "--gc-debug-root", "lib", "--gc-debug-snapshot-dir", "shots" } })
    {
        std::optional<bool> answer;
        gc::gui::makeMicrophoneRequest (flagsFor (arguments), system) ([&] (bool granted) { answer = granted; });
        CHECK (answer == true);
        CHECK (prompts == 0);
    }

    std::optional<bool> answer;
    gc::gui::makeMicrophoneRequest (flagsFor ({}), system) ([&] (bool granted) { answer = granted; });
    CHECK_FALSE (answer.has_value());
    CHECK (prompts == 1);
}
#endif
