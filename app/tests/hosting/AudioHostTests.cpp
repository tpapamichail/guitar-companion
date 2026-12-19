// AudioHost: one device callback for the player and the guitar rig (decision 21
// re-decided). Driven through the real juce::AudioDeviceManager with a manual
// test device (TestAudioDevice.h): no hardware, deterministic.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "HostingTestSupport.h"
#include "TestAudioDevice.h"
#include "support/AudioTestSupport.h"

#include "gc/audio/PlaybackEngine.h"
#include "gc/hosting/AudioHost.h"

#include <memory>

using Catch::Approx;
using gc::hosting::AudioHost;
using gc::test::ManualDevice;

namespace
{
constexpr double rate = 48000;

struct Fixture
{
    gc::audio::PlaybackEngine player;
    AudioHost host { player, gc::test::manualDeviceTypes() };

    ManualDevice& device()
    {
        auto* d = gc::test::currentManualDevice (host.deviceManager());
        REQUIRE (d != nullptr);
        return *d;
    }

    void openAt48k()
    {
        REQUIRE (host.open().isEmpty());
        REQUIRE (host.setSampleRate (rate).isEmpty());
        REQUIRE (host.setBufferSize (128).isEmpty());
    }

    void loadTone (const juce::File& file, double frequency = 440, float amplitude = 0.5f, double seconds = 4)
    {
        gc::test::writeTone (file, seconds, rate, 2,
                             [=] (juce::int64 n, double sr) { return gc::test::sine (frequency, amplitude, n, sr); });
        player.load ({ { gc::StemKind::guitar, file } });
    }
};

/** A sine on one device input channel, silence on the others. */
gc::test::InputSignal sineOn (int channel, double frequency, float amplitude)
{
    return [=] (int c, juce::int64 frame, double sr)
    { return c == channel ? gc::test::sine (frequency, amplitude, frame, sr) : 0.0f; };
}

float peak (const juce::AudioBuffer<float>& b, int channel, int start, int end)
{
    return b.getMagnitude (channel, start, end - start);
}
} // namespace

TEST_CASE ("AudioHost: the player plays on a device without input channels", "[hosting][host]")
{
    gc::test::TempDirectory dir;
    Fixture f;
    f.loadTone (dir / "guitar.wav");
    f.openAt48k();

    const auto status = f.host.status();
    CHECK (status.isOpen);
    CHECK (status.deviceType == "GC Test");
    CHECK (status.outputDevice == "GC Test Output");
    CHECK (status.inputDevice.empty());
    CHECK_FALSE (status.inputChannel.has_value());
    CHECK (status.inputChannelCount == 0);
    CHECK (status.sampleRate == rate);
    CHECK (status.bufferFrames == 128);

    f.player.play();
    juce::AudioBuffer<float> out;
    f.device().pump (100, {}, &out);
    REQUIRE (out.getNumSamples() == 100 * 128);
    CHECK (peak (out, 0, 6400, 12800) == Approx (0.5).margin (0.02));
    CHECK (peak (out, 1, 6400, 12800) == Approx (0.5).margin (0.02));
    CHECK (f.player.currentFrame() == 100 * 128);
}

TEST_CASE ("AudioHost: the rig's monitor is mixed into the player's output", "[hosting][host]")
{
    gc::test::TempDirectory dir;
    Fixture f;
    f.loadTone (dir / "guitar.wav", 440, 0.5f);
    f.openAt48k();
    REQUIRE (f.host.setInput ("GC Test Input", 1).isEmpty());
    REQUIRE (f.host.setInputEnabled (true).isEmpty());

    const auto status = f.host.status();
    CHECK (status.inputDevice == "GC Test Input");
    CHECK (status.inputChannel == 1);
    CHECK (status.inputChannelCount == 2);

    f.player.play();
    juce::AudioBuffer<float> out;
    // The guitar (1 kHz, 0.25) arrives on input 2; the flat rig monitors it at 0.8.
    f.device().pump (100, sineOn (1, 1000, 0.25f), &out);
    for (int channel = 0; channel < 2; ++channel)
    {
        CHECK (gc::test::toneAmplitude (out, channel, 440, rate, 6400, 12800) == Approx (0.5).margin (0.01));
        CHECK (gc::test::toneAmplitude (out, channel, 1000, rate, 6400, 12800) == Approx (0.2).margin (0.01));
    }
}

TEST_CASE ("AudioHost: the input channel and monitoring choose what is heard", "[hosting][host]")
{
    Fixture f;
    f.openAt48k();
    REQUIRE (f.host.setInput ("GC Test Input", 1).isEmpty());
    REQUIRE (f.host.setInputEnabled (true).isEmpty());

    juce::AudioBuffer<float> out;
    f.device().pump (50, sineOn (0, 1000, 0.25f), &out);
    CHECK (peak (out, 0, 0, out.getNumSamples()) == 0.0f); // the guitar is on input 1, not 2

    REQUIRE (f.host.setInput ("GC Test Input", 0).isEmpty());
    CHECK (f.host.status().inputChannel == 0);
    out.setSize (2, 0);
    f.device().pump (50, sineOn (0, 1000, 0.25f), &out);
    CHECK (peak (out, 0, 3200, 6400) == Approx (0.2).margin (0.01));

    auto settings = f.host.rig().settings();
    settings.monitoring = false;
    f.host.rig().setSettings (settings);
    out.setSize (2, 0);
    f.device().pump (50, sineOn (0, 1000, 0.25f), &out);
    CHECK (peak (out, 0, 3200, 6400) == Approx (0).margin (1e-4));

    SECTION ("a channel beyond the device's is clamped to its last channel")
    {
        REQUIRE (f.host.setInput ("GC Test Mic", 5).isEmpty());
        CHECK (f.host.status().inputDevice == "GC Test Mic");
        CHECK (f.host.status().inputChannel == 0);
    }

    SECTION ("disabling the input closes the input channels")
    {
        REQUIRE (f.host.setInputEnabled (false).isEmpty());
        CHECK (f.host.status().inputChannelCount == 0);
        CHECK_FALSE (f.host.status().inputChannel.has_value());
    }
}

TEST_CASE ("AudioHost: a device restart keeps the playback position", "[hosting][host]")
{
    gc::test::TempDirectory dir;
    Fixture f;
    f.loadTone (dir / "guitar.wav");
    f.openAt48k();
    f.player.play();
    f.device().pump (20, {});
    const auto frame = f.player.currentFrame();
    REQUIRE (frame == 20 * 128);

    const auto opens = f.device().openCount;
    REQUIRE (f.host.setBufferSize (256).isEmpty());
    CHECK ((f.device().openCount > opens || f.device().deviceFrame == 0)); // reopened
    CHECK (f.host.status().bufferFrames == 256);
    CHECK (f.player.currentFrame() == frame);
    CHECK (f.player.isPlaying());

    f.device().pump (10, {});
    CHECK (f.player.currentFrame() == frame + 10 * 256);

    // Enabling the guitar input restarts the device too.
    REQUIRE (f.host.setInputEnabled (true).isEmpty());
    CHECK (f.player.currentFrame() == frame + 10 * 256);
    f.device().pump (1, {});
    CHECK (f.player.currentFrame() == frame + 11 * 256);
}

TEST_CASE ("AudioHost: buffer sizes snap to what the device offers", "[hosting][host]")
{
    Fixture f;
    f.openAt48k();
    REQUIRE (f.host.setBufferSize (200).isEmpty());
    CHECK (f.host.status().bufferFrames == 256);
    REQUIRE (f.host.setBufferSize (32).isEmpty());
    CHECK (f.host.status().bufferFrames == 64);
    CHECK (f.host.status().availableBufferSizes == std::vector<int> { 64, 128, 256, 512 });
    CHECK (f.host.status().availableSampleRates == std::vector<double> { 44100, 48000 });
}

TEST_CASE ("AudioHost: latency figures come from the device and the plug-in", "[hosting][host]")
{
    Fixture f;
    f.openAt48k();

    auto latency = f.host.latency();
    CHECK (latency.inputFrames == 0); // no input open
    CHECK (latency.outputFrames == ManualDevice::outputLatency);

    REQUIRE (f.host.setInputEnabled (true).isEmpty());
    latency = f.host.latency();
    CHECK (latency.sampleRate == rate);
    CHECK (latency.inputFrames == ManualDevice::inputLatency);
    CHECK (latency.outputFrames == ManualDevice::outputLatency);
    CHECK (latency.bufferFrames == 128);
    CHECK (latency.pluginFrames == 0);
    CHECK (latency.monitoringSeconds() == Approx ((32.0 + 64.0 + 2 * 128.0) / rate));
    CHECK (latency.inputSeconds() == Approx (32.0 / rate));
}

TEST_CASE ("AudioHost: take alignment uses the render clock and the output latency", "[hosting][host][takes]")
{
    gc::test::TempDirectory dir;
    Fixture f;
    f.loadTone (dir / "guitar.wav");
    f.openAt48k();
    REQUIRE (f.host.setInputEnabled (true).isEmpty());

    CHECK_FALSE (f.host.takeAlignment (0).has_value()); // stopped

    f.player.setRate (0.75f);
    f.player.play();
    f.device().pump (10, {});
    REQUIRE (f.host.captureClock() == f.player.renderClock());

    const auto alignment = f.host.takeAlignment (0.012);
    REQUIRE (alignment.has_value());
    CHECK (alignment->sampleRate == rate);
    CHECK (alignment->startSample == f.player.renderClock());
    CHECK (alignment->songTimeAtStart == Approx (*f.player.songTime (alignment->startSample)));
    CHECK (alignment->rate == Approx (0.75));
    CHECK (alignment->inputLatencySamples == ManualDevice::inputLatency);
    CHECK (alignment->outputLatencySamples == ManualDevice::outputLatency + f.player.latencyFrames());
    CHECK (alignment->userCorrectionSeconds == Approx (0.012));
}

TEST_CASE ("AudioHost: a take records the processed guitar stamped with the capture clock", "[hosting][host][takes]")
{
    gc::test::TempDirectory dir;
    Fixture f;
    f.openAt48k();
    REQUIRE (f.host.setInputEnabled (true).isEmpty());
    auto settings = f.host.rig().settings();
    settings.monitoring = false; // recording works either way
    f.host.rig().setSettings (settings);

    const auto signal = sineOn (0, 220, 0.25f);
    f.device().pump (5, signal);
    auto recorder = std::make_shared<gc::studio::TakeRecorder> (dir / "take.wav", rate);
    const auto clockAtAttach = f.host.captureClock();
    f.host.attachRecorder (recorder);
    f.device().pump (10, signal);
    CHECK (f.host.detachRecorder() == recorder);
    f.device().pump (5, signal);

    const auto raw = recorder->finish();
    CHECK (raw.firstCaptureSample == clockAtAttach);
    CHECK (raw.frames == 10 * 128);
    CHECK (raw.sampleRate == rate);
    CHECK (raw.droppedFrames == 0);
    const auto recorded = gc::test::readAll (raw.file);
    CHECK (gc::test::audioPeak (recorded.buffer) == Approx (0.25).margin (0.01));
}

TEST_CASE ("AudioHost: the tuner hears the dry input off the audio thread", "[hosting][host][tuner]")
{
    Fixture f;
    f.openAt48k();
    REQUIRE (f.host.setInputEnabled (true).isEmpty());

    f.device().pump (40, sineOn (0, 110, 0.3f));
    CHECK (f.host.pollTuner().empty()); // off by default

    f.host.setTunerEnabled (true);
    f.device().pump (375, sineOn (0, 110, 0.3f)); // one second
    const auto updates = f.host.pollTuner();
    REQUIRE (updates.size() >= 10);
    REQUIRE (updates.back().pitch.has_value());
    CHECK (updates.back().pitch->frequency == Approx (110).margin (0.5));
    CHECK (updates.back().peak == Approx (0.3).margin (0.01));
    CHECK (f.host.pollTuner().empty());
}

TEST_CASE ("AudioHost: a plug-in in the slot processes the monitored guitar", "[hosting][host][plugin]")
{
    Fixture f;
    f.openAt48k();
    REQUIRE (f.host.setInputEnabled (true).isEmpty());

    juce::AudioBuffer<float> out;
    f.device().pump (20, sineOn (0, 1000, 0.25f), &out);
    CHECK (peak (out, 0, 1280, 2560) == Approx (0.2).margin (0.01));

    // Loaded while the device runs.
    REQUIRE (f.host.pluginSlot().load (gc::test::makeTestGainPlugin (0.5f)));
    out.setSize (2, 0);
    f.device().pump (20, sineOn (0, 1000, 0.25f), &out);
    CHECK (peak (out, 0, 1280, 2560) == Approx (0.1).margin (0.01));
    CHECK (peak (out, 1, 1280, 2560) == Approx (0.1).margin (0.01));

    f.host.pluginSlot().clear();
    out.setSize (2, 0);
    f.device().pump (20, sineOn (0, 1000, 0.25f), &out);
    CHECK (peak (out, 0, 1280, 2560) == Approx (0.2).margin (0.01));
}

TEST_CASE ("AudioHost: the device state is saved and restored", "[hosting][host]")
{
    juce::String saved;
    {
        Fixture f;
        f.openAt48k();
        REQUIRE (f.host.setBufferSize (256).isEmpty());
        saved = f.host.stateXml();
    }
    CHECK (saved.contains ("GC Test"));

    Fixture g;
    REQUIRE (g.host.open (saved).isEmpty());
    CHECK (g.host.status().bufferFrames == 256);
    CHECK (g.host.status().sampleRate == rate);
    CHECK (g.host.status().inputChannelCount == 0); // the guitar input opens only on request
}

TEST_CASE ("AudioHost: rig settings choose the input and the buffer size", "[hosting][host]")
{
    Fixture f;
    f.openAt48k();
    gc::RigSettings settings;
    settings.inputDeviceName = "GC Test Mic";
    settings.inputChannel = 0;
    settings.bufferFrames = 512;
    settings.drive = 0.5f;
    REQUIRE (f.host.applyRigSettings (settings).isEmpty());
    CHECK (f.host.rig().settings().drive == Approx (0.5));
    CHECK (f.host.status().bufferFrames == 512);

    REQUIRE (f.host.setInputEnabled (true).isEmpty());
    CHECK (f.host.status().inputDevice == "GC Test Mic");
    CHECK (f.host.status().inputChannelCount == 1);
}

TEST_CASE ("AudioHost: the session input opens and closes the guitar input", "[hosting][host]")
{
    gc::test::TempDirectory dir;
    Fixture f;
    f.openAt48k();
    auto input = f.host.makeSessionInput();
    input->start();
    CHECK (f.host.isInputEnabled());
    CHECK (f.host.status().inputChannelCount == 2);

    auto recorder = std::make_shared<gc::studio::TakeRecorder> (dir / "take.wav", rate);
    f.host.attachRecorder (recorder);
    input->detachCapture();
    f.device().pump (5, sineOn (0, 220, 0.25f));
    CHECK_THROWS (recorder->finish()); // nothing was recorded after the detach

    input->stop();
    CHECK_FALSE (f.host.isInputEnabled());
    CHECK (f.host.status().inputChannelCount == 0);
}

TEST_CASE ("AudioHost: the player's audible clock includes the device's output latency", "[hosting][host]")
{
    gc::test::TempDirectory dir;
    Fixture f;
    f.loadTone (dir / "guitar.wav");
    f.openAt48k();
    f.player.play();
    f.device().pump (10, {});
    const auto playhead = f.player.currentFrame();
    REQUIRE (playhead == 1280);

    // Line "b" starts between the frame heard with and without the device latency.
    const auto heardWithoutDevice = static_cast<double> (playhead - f.player.latencyFrames());
    const std::vector<gc::Lyrics::Line> rows { { 0.0, "a", {} },
                                               { (heardWithoutDevice - ManualDevice::outputLatency / 2.0) / rate,
                                                 "b", {} } };
    CHECK (f.player.lyricIndex (rows) == std::optional<std::size_t> (0));
}
