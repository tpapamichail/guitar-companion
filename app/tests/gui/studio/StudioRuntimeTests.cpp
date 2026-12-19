// StudioRuntime: the studio wired into the app (audio host, catalog, studio
// controller, guitar and plug-in editor windows), headless on the test device.
#include <catch2/catch_test_macros.hpp>

#include "StudioUiTestSupport.h"
#include "app/AppControllerTestSupport.h"
#include "hosting/HostingTestSupport.h"
#include "hosting/TestAudioDevice.h"

#include "gc/gui/studio/StudioRuntime.h"

namespace
{
struct RuntimeFixture : gc::test::AppFixture
{
    gc::persist::SettingsStore settings { root.child ("settings.json") };
    std::unique_ptr<gc::gui::StudioRuntime> runtime;

    RuntimeFixture() { start(); }
    ~RuntimeFixture() { runtime.reset(); }

    void start()
    {
        runtime.reset();
        gc::gui::StudioRuntimeOptions options;
        options.deviceTypes = gc::test::manualDeviceTypes();
        options.pluginScanner = gc::test::pluginScanner();
        options.studio.temporaryDirectory = root.child ("tmp");
        runtime = std::make_unique<gc::gui::StudioRuntime> (app(), settings, executor, nullptr, std::move (options));
    }
};
} // namespace

TEST_CASE ("StudioRuntime: the studio and the audio output join the app while it exists", "[gui][studio][runtime]")
{
    RuntimeFixture f;
    CHECK (f.runtime->deviceError().isEmpty());
    CHECK (f.runtime->audioHost().status().isOpen);
    CHECK (&f.app().studioHooks() == &f.runtime->studio());

    auto song = f.addSeparatedSong();
    REQUIRE (f.runtime->audioHost().setSampleRate (48000).isEmpty());
    f.app().loadPlayer (song);
    f.executor.drain();
    CHECK (f.runtime->audioHost().status().sampleRate == 44100.0); // the song's rate

    f.runtime.reset();
    CHECK (dynamic_cast<gc::app::StudioController*> (&f.app().studioHooks()) == nullptr);
    CHECK_FALSE (f.app().studioHooks().isRecording());
}

TEST_CASE ("StudioRuntime: the guitar window follows the app's flag; closing it clears the flag", "[gui][studio][runtime]")
{
    RuntimeFixture f;
    CHECK (f.runtime->guitarWindow() == nullptr);
    f.app().setShowGuitarPanel (true);
    REQUIRE (f.runtime->guitarWindow() != nullptr);
    CHECK (f.runtime->guitarWindow()->isVisible());
    CHECK (f.runtime->guitarWindow()->getName() == "Guitar");
    CHECK (f.runtime->guitarWindow()->getWidth() >= 380);

    f.runtime->guitarWindow()->closeButtonPressed();
    CHECK_FALSE (f.app().showGuitarPanel());
    CHECK (f.runtime->guitarWindow() == nullptr);
}

TEST_CASE ("StudioRuntime: the device state is saved and reopened; the buffer size comes from the rig settings", "[gui][studio][runtime]")
{
    RuntimeFixture f;
    REQUIRE (f.runtime->audioHost().setSampleRate (44100).isEmpty());
    f.runtime->saveDeviceState();
    const auto saved = f.settings.getString ("audioDevice");
    REQUIRE (saved.has_value());
    CHECK (saved->contains ("GC Test Output"));
    f.runtime->studio().setBufferFrames (256);

    f.start();
    CHECK (f.runtime->deviceError().isEmpty());
    CHECK (f.runtime->audioHost().status().outputDevice == "GC Test Output");
    CHECK (f.runtime->audioHost().status().sampleRate == 44100.0);
    CHECK (f.runtime->audioHost().status().bufferFrames == 256);
}

TEST_CASE ("StudioRuntime: the tuner is polled by the timer's work", "[gui][studio][runtime]")
{
    RuntimeFixture f;
    f.runtime->studio().setInput (true);
    auto* device = gc::test::currentManualDevice (f.runtime->audioHost().deviceManager());
    REQUIRE (device != nullptr);
    device->pump (40, [] (int channel, juce::int64 frame, double sr) {
        return channel == 0 ? gc::test::sine (196, 0.4f, frame, sr) : 0.0f;
    });
    f.runtime->tick();
    REQUIRE (f.runtime->studio().tuning().has_value());
    CHECK (f.runtime->studio().tuning()->noteName() == "G");
}

TEST_CASE ("StudioRuntime: the plug-in editor opens and closes before the plug-in changes", "[gui][studio][runtime][plugin]")
{
    RuntimeFixture f;
    REQUIRE (f.runtime->pluginCatalog().scanFile ("VST3", gc::test::testPluginBundle().getFullPathName()));
    auto& studio = f.runtime->studio();
    studio.refreshDevices();
    REQUIRE (studio.plugins().size() == 1);

    f.runtime->showPluginEditor(); // nothing inserted: no window
    CHECK (f.runtime->pluginEditorWindow() == nullptr);

    studio.setInput (true);
    studio.loadPlugin (studio.plugins()[0].reference);
    REQUIRE (studio.hasPlugin());
    f.runtime->showPluginEditor();
    REQUIRE (f.runtime->pluginEditorWindow() != nullptr);
    CHECK (f.runtime->pluginEditorWindow()->getName() == "GC Test Gain");
    CHECK (f.runtime->pluginEditorWindow()->editor() != nullptr);

    studio.loadPlugin (std::nullopt);
    CHECK (f.runtime->pluginEditorWindow() == nullptr);
}
