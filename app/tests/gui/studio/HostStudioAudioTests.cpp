// StudioController on the real audio host (WP9) with the manual test device and
// the gc_test_plugin VST3: takes, tuner, device settings, plug-ins, song rate.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "app/StudioTestSupport.h"
#include "hosting/HostingTestSupport.h"
#include "hosting/TestAudioDevice.h"
#include "support/AudioTestSupport.h"

#include "gc/gui/studio/HostStudioAudio.h"

#include <cmath>

using Catch::Approx;
using gc::test::ManualDevice;

namespace
{
/** AppController + StudioController + AudioHost on the manual device. The host
    is declared after the engine (in AppFixture), so it is destroyed first. */
struct HostFixture : gc::test::AppFixture
{
    gc::persist::SettingsStore settings { root.child ("settings.json") };
    gc::hosting::AudioHost host { engine, gc::test::manualDeviceTypes() };
    gc::hosting::PluginCatalog catalog { root.child ("plugins.xml"), gc::test::pluginScanner() };
    gc::gui::HostStudioAudio audio { host, catalog };
    std::unique_ptr<gc::app::StudioController> studio;

    HostFixture()
    {
        REQUIRE (host.open().isEmpty());
        app().setAudioOutput (&audio);
        gc::app::StudioController::Options options;
        options.temporaryDirectory = root.child ("tmp");
        studio = std::make_unique<gc::app::StudioController> (app(), audio, &settings, executor, options);
    }

    ~HostFixture()
    {
        studio.reset();
        app().setAudioOutput (nullptr);
        host.close();
    }

    ManualDevice& device()
    {
        auto* d = gc::test::currentManualDevice (host.deviceManager());
        REQUIRE (d != nullptr);
        return *d;
    }

    gc::Song loadedSong()
    {
        auto song = addSeparatedSong ({ gc::StemKind::vocals, gc::StemKind::instrumental }, "Separated", 6);
        app().loadPlayer (song);
        executor.drain();
        REQUIRE (app().loadedSongID() == std::optional<gc::Uuid> (song.id));
        return song;
    }
};

double onset (const juce::File& take)
{
    const auto audio = gc::test::readAll (take);
    for (int i = 0; i < audio.buffer.getNumSamples(); ++i)
        if (std::abs (audio.buffer.getSample (0, i)) > 0.1f)
            return i / audio.sampleRate;
    return -1;
}
} // namespace

TEST_CASE ("HostStudioAudio: a loaded song opens the device at its rate", "[gui][studio][hosting]")
{
    HostFixture f;
    REQUIRE (f.host.setSampleRate (48000).isEmpty());
    f.loadedSong(); // stems are 44.1 kHz
    CHECK (f.host.status().sampleRate == 44100.0);
    CHECK (f.audio.captureSampleRate() == 44100.0);
}

TEST_CASE ("HostStudioAudio: record then stop produces a take aligned through the device clock", "[gui][studio][hosting][takes]")
{
    HostFixture f;
    const auto song = f.loadedSong();
    const double rate = f.host.status().sampleRate;

    f.studio->toggleRecording();
    REQUIRE (f.studio->isRecording());
    CHECK (f.host.isInputEnabled()); // opened for the take
    CHECK (f.app().isPlaying());
    const auto atStart = f.host.takeAlignment (0);
    REQUIRE (atStart.has_value());

    // A burst on input 1, 0.5 s of device frames after recording started.
    const auto burstFrame = f.device().deviceFrame + static_cast<juce::int64> (0.5 * rate);
    f.device().pump (static_cast<int> (rate / 128), [&] (int channel, juce::int64 frame, double sr) {
        if (channel != 0 || frame < burstFrame || frame >= burstFrame + static_cast<juce::int64> (0.05 * sr))
            return 0.0f;
        return 0.5f * static_cast<float> (std::sin (2 * juce::MathConstants<double>::pi * 440 * static_cast<double> (frame) / sr));
    });
    f.studio->toggleRecording();
    CHECK_FALSE (f.host.isInputEnabled()); // the take's input closed with it
    f.executor.drain();

    const auto stored = f.stored (song.id);
    REQUIRE (stored.takes.size() == 1);
    const auto file = f.paths.songDirectory (song.id).getChildFile (stored.takes[0].fileName);
    REQUIRE (file.existsAsFile());
    // Played when the song at T was heard: input latency + device output latency + the player's delay earlier.
    const auto latency = ManualDevice::inputLatency + ManualDevice::outputLatency + f.engine.latencyFrames();
    const auto expected = atStart->songTimeAtStart + (0.5 * rate - latency) / rate;
    CHECK (onset (file) == Approx (expected).margin (0.003));
}

TEST_CASE ("HostStudioAudio: the tuner hears the guitar input", "[gui][studio][hosting][tuner]")
{
    HostFixture f;
    f.studio->setInput (true);
    REQUIRE (f.host.isInputEnabled());
    CHECK (f.studio->latency() > 0);
    f.device().pump (40, [] (int channel, juce::int64 frame, double sr) {
        return channel == 0 ? gc::test::sine (110, 0.5f, frame, sr) : 0.0f;
    });
    f.studio->poll();
    REQUIRE (f.studio->tuning().has_value());
    CHECK (f.studio->tuning()->noteName() == "A");
    CHECK (f.studio->tuning()->octave() == 2);
    CHECK (f.studio->inputPeak() == Approx (0.5f).margin (0.01f));
}

TEST_CASE ("HostStudioAudio: devices, channel and buffer size reach the host", "[gui][studio][hosting]")
{
    HostFixture f;
    f.studio->refreshDevices();
    REQUIRE (f.studio->inputDevices().size() == 2);
    CHECK (f.studio->inputDevices()[0] == gc::app::StudioInputDevice { "GC Test Input", 2 });
    CHECK (f.studio->inputDevices()[1] == gc::app::StudioInputDevice { "GC Test Mic", 1 });
    CHECK (f.audio.defaultInputName() == "GC Test Input");

    f.studio->setInput (true);
    f.studio->setInputChannel (1);
    CHECK (f.host.status().inputChannel == std::optional<int> (1));
    f.studio->setInputDevice ("GC Test Mic");
    CHECK (f.host.status().inputDevice == "GC Test Mic");
    CHECK (f.host.status().inputChannel == std::optional<int> (0)); // clamped to the mic's one channel
    f.studio->setBufferFrames (256);
    CHECK (f.host.status().bufferFrames == 256);
    CHECK (f.studio->isInputOn());
}

TEST_CASE ("HostStudioAudio: plug-ins come from the catalog and load into the rig", "[gui][studio][hosting][plugin]")
{
    HostFixture f;
    REQUIRE (f.catalog.scanFile ("VST3", gc::test::testPluginBundle().getFullPathName()));
    f.studio->refreshDevices();
    REQUIRE (f.studio->plugins().size() == 1);
    const auto plugin = f.studio->plugins()[0];
    CHECK (plugin.name == "GC Test Gain");
    CHECK (plugin.reference.format == "VST3");

    f.studio->setInput (true);
    f.studio->loadPlugin (plugin.reference);
    CHECK (f.studio->hasPlugin());
    REQUIRE (f.audio.pluginInstance() != nullptr);
    CHECK (f.audio.pluginInstance()->getName() == "GC Test Gain");

    f.studio->loadPlugin (gc::PluginReference { "VST3", "not-installed" });
    CHECK_FALSE (f.studio->settings().pluginID.has_value());
    REQUIRE (f.app().alert().has_value());
    CHECK (f.app().alert()->message == "The plug-in is not installed or was not found by the last scan.");
    CHECK (f.audio.pluginInstance() != nullptr); // the previous one stays

    f.studio->loadPlugin (std::nullopt);
    CHECK_FALSE (f.studio->hasPlugin());
    CHECK (f.audio.pluginInstance() == nullptr);
}

TEST_CASE ("HostStudioAudio: practice time is recorded while the device plays the song", "[gui][studio][hosting][stats]")
{
    // Same as the device-less case in StudioControllerTests, with the WP9 test
    // device rendering the song; the second session ends with the song itself.
    HostFixture f;
    auto clock = gc::Date::fromUnix (1'750'000'000);
    gc::app::StudioController::Options options;
    options.temporaryDirectory = f.root.child ("tmp");
    options.now = [&clock] { return clock; };
    f.studio = std::make_unique<gc::app::StudioController> (f.app(), f.audio, &f.settings, f.executor, options);
    const auto song = f.loadedSong();
    const double rate = f.host.status().sampleRate;

    f.app().togglePlayback();
    const auto silence = [] (int, juce::int64, double) { return 0.0f; };
    const auto blocks = [&] (double seconds) { return static_cast<int> (seconds * rate / f.device().getCurrentBufferSizeSamples()); };
    f.device().pump (blocks (2), silence);
    CHECK (f.app().currentTime() > 1.5);
    clock = clock.adding (12);
    f.app().togglePlayback(); // pause
    f.studio->finishSession();
    REQUIRE (f.app().manager().store().sessions().size() == 1);
    CHECK (f.app().manager().store().sessions()[0].seconds == Approx (12));

    // Play to the end of the 6 s song: the finished transport stops the clock.
    f.app().togglePlayback();
    f.device().pump (blocks (5), silence);
    clock = clock.adding (11);
    f.app().dispatchNotifications();
    CHECK_FALSE (f.app().isPlaying());
    clock = clock.adding (100); // idle time after the song ended does not count
    f.studio->finishSession();

    const auto sessions = f.app().manager().store().sessions();
    REQUIRE (sessions.size() == 2);
    CHECK (sessions[1].songID == std::optional<gc::Uuid> (song.id));
    CHECK (sessions[1].seconds == Approx (11));
    CHECK (f.studio->stats().totalSeconds == Approx (23));
}
