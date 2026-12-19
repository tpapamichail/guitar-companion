// App wiring: the audio-host output adapter and the instance rule for
// plug-in scan children and debug runs.
#include "../hosting/TestAudioDevice.h"
#include "gc/gui/AppWiring.h"
#include "gc/hosting/PluginScanProcess.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE ("Loading a song opens the device at the song's rate", "[gui][wiring]")
{
    gc::audio::PlaybackEngine player;
    gc::hosting::AudioHost host (player, gc::test::manualDeviceTypes());
    REQUIRE (host.open().isEmpty());
    gc::gui::AudioHostOutput output (host);

    output.songLoaded (48000);
    CHECK (output.lastError().isEmpty());
    CHECK (host.status().sampleRate == 48000);
    output.songLoaded (44100);
    CHECK (host.status().sampleRate == 44100);
    output.songUnloaded();
    CHECK (host.status().sampleRate == 44100);
    host.close();
}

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
