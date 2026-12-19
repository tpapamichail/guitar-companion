// StudioController: the port of the Swift StudioModel (guitar input, tuner,
// effects, takes, practice statistics), driven through a fake StudioAudio.
// The host-backed variant (real AudioHost, test device, gc_test_plugin) is in
// tests/gui/studio/HostStudioAudioTests.cpp.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "StudioTestSupport.h"
#include "support/AudioTestSupport.h"

#include <cmath>

using Catch::Approx;
using gc::RigSettings;
using gc::test::StudioFixture;

namespace
{
/** A 440 Hz burst of 50 ms at capture sample `at` (Swift debugRecordSynthetic). */
std::function<float (juce::int64)> burstAt (juce::int64 at, double rate = 48000)
{
    return [=] (juce::int64 n) {
        if (n < at || n >= at + static_cast<juce::int64> (0.05 * rate))
            return 0.0f;
        return 0.5f * static_cast<float> (std::sin (2 * juce::MathConstants<double>::pi * 440 * static_cast<double> (n) / rate));
    };
}

/** Song time (s) of the first sample above half the burst's amplitude. */
double onset (const juce::File& take)
{
    const auto audio = gc::test::readAll (take);
    for (int i = 0; i < audio.buffer.getNumSamples(); ++i)
        if (std::abs (audio.buffer.getSample (0, i)) > 0.25f)
            return i / audio.sampleRate;
    return -1;
}

gc::studio::TunerStream::Update update (double frequency, double clarity, float peak)
{
    gc::studio::TunerStream::Update u;
    u.pitch = gc::studio::DetectedPitch { frequency, clarity };
    u.peak = peak;
    return u;
}
} // namespace

TEST_CASE ("StudioController: rig settings come from the store, default Clean, and are applied and saved", "[app][studio-controller]")
{
    SECTION ("nothing stored: the Clean preset")
    {
        StudioFixture f;
        CHECK (f.studio->settings() == RigSettings::preset (RigSettings::Preset::clean));
        REQUIRE_FALSE (f.audio.applied.empty());
        CHECK (f.audio.applied.back() == f.studio->settings());
    }

    SECTION ("stored settings are used and edits are written back")
    {
        auto stored = RigSettings::preset (RigSettings::Preset::lead);
        stored.latencyNudgeMS = 12;
        StudioFixture f ([&] (gc::persist::SettingsStore& s) { s.set ("rigSettings", gc::encodeRigSettings (stored)); });
        CHECK (f.studio->settings() == stored);

        auto edited = stored;
        edited.reverbMix = 0.5f;
        f.studio->setSettings (edited);
        CHECK (f.audio.applied.back() == edited);
        CHECK (gc::decodeRigSettings (*f.settings.get ("rigSettings")) == edited);
    }

    SECTION ("tones keep the interface and the listening level")
    {
        StudioFixture f;
        auto s = f.studio->settings();
        s.outputVolume = 0.4f;
        s.inputChannel = 1;
        f.studio->setSettings (s);
        f.studio->applyTone (RigSettings::Preset::crunch);
        CHECK (f.studio->settings().activeTone() == std::optional<RigSettings::Preset> (RigSettings::Preset::crunch));
        CHECK (f.studio->settings().outputVolume == 0.4f);
        CHECK (f.studio->settings().inputChannel == 1);
    }
}

TEST_CASE ("StudioController: the guitar input opens through the session and resets the display when off", "[app][studio-controller]")
{
    StudioFixture f;
    int changes = 0;
    struct Counter final : gc::app::StudioController::Listener
    {
        int& n;
        explicit Counter (int& count) : n (count) {}
        void studioChanged() override { ++n; }
    } counter (changes);
    f.studio->addListener (&counter);

    f.studio->setInput (true);
    CHECK (f.studio->isInputOn());
    REQUIRE (f.audio.inputs.size() == 1);
    CHECK (f.audio.inputs[0]->starts == 1);
    CHECK (f.studio->latency() == Approx (0.0075));
    CHECK (changes > 0);

    f.audio.tunerUpdates = { update (110, 0.95, 0.3f), update (220, 0.95, 1.0f) };
    f.studio->poll();
    CHECK (f.studio->inputPeak() == 1.0f);
    CHECK (f.studio->isClipping());
    REQUIRE (f.studio->tuning().has_value());
    CHECK (f.studio->tuning()->noteName() == "A");
    CHECK (f.studio->tuning()->octave() == 3);

    f.studio->setInput (false);
    CHECK_FALSE (f.studio->isInputOn());
    CHECK (f.audio.inputs[0]->stops == 1);
    CHECK_FALSE (f.studio->tuning().has_value());
    CHECK (f.studio->inputPeak() == 0.0f);
    CHECK_FALSE (f.studio->isClipping());
    CHECK (f.studio->latency() == 0.0);
    f.studio->removeListener (&counter);
}

TEST_CASE ("StudioController: the tuner shows only clear pitches, against the saved reference", "[app][studio-controller]")
{
    StudioFixture f ([] (gc::persist::SettingsStore& s) { s.set ("tunerReference", 432.0); });
    CHECK (f.studio->reference() == 432.0);
    f.studio->setInput (true);

    f.audio.tunerUpdates = { update (440, 0.5, 0.2f) };
    f.studio->poll();
    CHECK_FALSE (f.studio->tuning().has_value());
    CHECK (f.studio->inputPeak() == 0.2f);

    f.audio.tunerUpdates = { update (432, 0.9, 0.2f) };
    f.studio->poll();
    REQUIRE (f.studio->tuning().has_value());
    CHECK (f.studio->tuning()->cents == Approx (0).margin (0.01));

    f.studio->setReference (460);
    CHECK (f.studio->reference() == 450.0);
    CHECK (f.settings.getDouble ("tunerReference") == std::optional<double> (450.0));
}

TEST_CASE ("StudioController: a denied microphone or a failing input leaves the input off with an alert", "[app][studio-controller]")
{
    SECTION ("denied")
    {
        StudioFixture f;
        f.microphoneGranted = false;
        f.studio->setInput (true);
        CHECK_FALSE (f.studio->isInputOn());
        CHECK (f.audio.inputs.empty());
        REQUIRE (f.app().alert().has_value());
        CHECK (f.app().alert()->title == "Microphone Access Needed");
    }

    SECTION ("the device fails")
    {
        StudioFixture f;
        f.audio.failInput = true;
        f.studio->setInput (true);
        CHECK_FALSE (f.studio->isInputOn());
        REQUIRE (f.app().alert().has_value());
        CHECK (f.app().alert()->message == "The input device is busy.");
    }
}

TEST_CASE ("StudioController: recording needs a loaded song and no A-B loop", "[app][studio-controller]")
{
    StudioFixture f;
    CHECK (f.studio->recordingBlockReason() == std::optional<std::string> ("Open a song with stems first."));
    CHECK (f.studio->isRecordingBlocked());
    CHECK (f.app().studioHooks().isRecordingBlocked());

    f.studio->toggleRecording();
    CHECK_FALSE (f.studio->isRecording());
    REQUIRE (f.app().alert().has_value());
    CHECK (f.app().alert()->title == "Cannot Record");
    CHECK (f.app().alert()->message == "Open a song with stems first.");
    f.app().dismissAlert();

    f.loadedSong();
    CHECK_FALSE (f.studio->recordingBlockReason().has_value());
    f.app().setLoop (gc::LoopRegion::make (1, 3));
    CHECK (f.studio->recordingBlockReason() == std::optional<std::string> ("Clear the A–B loop to record a take."));
    f.studio->toggleRecording();
    CHECK_FALSE (f.studio->isRecording());
    CHECK (f.audio.inputs.empty());
}

TEST_CASE ("StudioController: record then stop produces an aligned take", "[app][studio-controller][takes]")
{
    StudioFixture f;
    auto s = f.studio->settings();
    s.latencyNudgeMS = 10;
    f.studio->setSettings (s);
    const auto song = f.loadedSong();

    f.studio->toggleRecording();
    REQUIRE (f.studio->isRecording());
    CHECK (f.app().isPlaying()); // recording starts the transport
    REQUIRE (f.audio.alignments.size() == 1);
    CHECK (f.audio.alignments[0].userCorrectionSeconds == Approx (0.010));
    CHECK (f.audio.inputs.size() == 1); // an input opened for this take
    CHECK (f.app().studioHooks().isRecording());

    // The burst arrives 0.5 s after recording started (capture clock).
    const auto start = f.audio.clock;
    f.audio.capture (start, 48000, burstAt (start + 24000));
    f.studio->stopRecording();
    CHECK_FALSE (f.studio->isRecording());
    CHECK (f.studio->isProcessingTake());
    CHECK (f.audio.detaches == 1);
    CHECK (f.audio.inputs[0]->stops == 1); // the take's input closes with it
    CHECK (f.studio->isRecordingBlocked()); // the previous take is still being saved
    CHECK (f.studio->recordingBlockReason() == std::optional<std::string> ("The previous take is still being saved."));

    f.executor.drain();
    CHECK_FALSE (f.studio->isProcessingTake());
    CHECK_FALSE (f.app().alert().has_value());
    const auto stored = f.stored (song.id);
    REQUIRE (stored.takes.size() == 1);
    const auto& take = stored.takes[0];
    CHECK (take.name == "Take 1");
    CHECK (take.rate == 1.0);
    CHECK (take.date == f.clock);
    const auto file = f.paths.songDirectory (song.id).getChildFile (take.fileName);
    REQUIRE (file.existsAsFile());
    // song time = 0 + (24000 − 32 − 64 − 480) / 48000 = 0.488 s
    CHECK (onset (file) == Approx (0.488).margin (0.003));
    CHECK (take.start == Approx (0).margin (1e-9));
    CHECK (f.root.child ("tmp").findChildFiles (juce::File::findFiles, false).isEmpty()); // raw capture removed
}

TEST_CASE ("StudioController: transport changes end the take", "[app][studio-controller][takes]")
{
    SECTION ("pause")
    {
        StudioFixture f;
        f.loadedSong();
        f.studio->toggleRecording();
        REQUIRE (f.studio->isRecording());
        f.app().togglePlayback();
        CHECK_FALSE (f.studio->isRecording());
        CHECK (f.audio.detaches == 1);
    }

    SECTION ("an A-B loop")
    {
        StudioFixture f;
        f.loadedSong();
        f.studio->toggleRecording();
        REQUIRE (f.studio->isRecording());
        f.app().setLoop (gc::LoopRegion::make (1, 3));
        CHECK_FALSE (f.studio->isRecording());
    }

    SECTION ("seeking")
    {
        StudioFixture f;
        f.loadedSong();
        f.studio->toggleRecording();
        REQUIRE (f.studio->isRecording());
        f.app().seek (2);
        CHECK_FALSE (f.studio->isRecording());
    }
}

TEST_CASE ("StudioController: stopping before any audio arrived keeps nothing", "[app][studio-controller][takes]")
{
    StudioFixture f;
    const auto song = f.loadedSong();
    f.studio->toggleRecording();
    REQUIRE (f.studio->isRecording());
    f.studio->toggleRecording(); // stop
    CHECK (f.audio.detaches == 1);
    CHECK (f.studio->isProcessingTake());
    f.executor.drain();
    CHECK_FALSE (f.studio->isProcessingTake());
    CHECK_FALSE (f.app().alert().has_value());
    CHECK (f.stored (song.id).takes.empty());
}

TEST_CASE ("StudioController: a manual input stays on between takes", "[app][studio-controller][takes]")
{
    StudioFixture f;
    f.loadedSong();
    f.studio->setInput (true);
    f.studio->toggleRecording();
    REQUIRE (f.studio->isRecording());
    CHECK (f.audio.inputs.size() == 1); // reused
    f.studio->stopRecording();
    CHECK (f.studio->isInputOn());
    CHECK (f.audio.inputs[0]->stops == 0);
    CHECK (f.audio.inputs[0]->captureDetaches == 1);
    f.executor.drain();
}

TEST_CASE ("StudioController: device changes end the take and restart a manual input", "[app][studio-controller]")
{
    StudioFixture f;
    f.loadedSong();
    f.studio->setInput (true);
    f.studio->toggleRecording();
    REQUIRE (f.studio->isRecording());

    f.studio->setInputDevice ("GC Test Mic");
    CHECK_FALSE (f.studio->isRecording());
    CHECK (f.studio->settings().inputDeviceName == std::optional<std::string> ("GC Test Mic"));
    CHECK (f.audio.applied.back().inputDeviceName == std::optional<std::string> ("GC Test Mic"));
    CHECK (f.studio->isInputOn());
    REQUIRE (f.audio.inputs.size() == 2);
    CHECK (f.audio.inputs[0]->stops == 1);
    CHECK (f.audio.inputs[1]->starts == 1);

    f.studio->setInputChannel (1);
    CHECK (f.studio->settings().inputChannel == 1);
    f.studio->setBufferFrames (256);
    CHECK (f.studio->settings().bufferFrames == 256);
    CHECK (gc::decodeRigSettings (*f.settings.get ("rigSettings")).bufferFrames == 256);

    f.studio->setInputDevice ({});
    CHECK_FALSE (f.studio->settings().inputDeviceName.has_value());
    f.executor.drain();
}

TEST_CASE ("StudioController: an input that is off stays off on device changes", "[app][studio-controller]")
{
    StudioFixture f;
    f.studio->setInputDevice ("GC Test Mic");
    CHECK (f.studio->settings().inputDeviceName == std::optional<std::string> ("GC Test Mic"));
    CHECK (f.audio.applied.back().inputDeviceName == std::optional<std::string> ("GC Test Mic"));
    CHECK_FALSE (f.studio->isInputOn());
    CHECK (f.audio.inputs.empty());
}

TEST_CASE ("StudioController: devices and channel labels", "[app][studio-controller]")
{
    StudioFixture f;
    f.studio->refreshDevices();
    CHECK (f.studio->inputDevices() == f.audio.devices);
    CHECK (f.studio->channelLabels() == std::vector<std::string> { "Input 1", "Input 2" }); // default input
    f.studio->setInputDevice ("GC Test Mic");
    CHECK (f.studio->channelLabels() == std::vector<std::string> { "Input 1" });
    f.studio->setInputDevice ("Unplugged");
    CHECK (f.studio->channelLabels() == std::vector<std::string> { "Input 1" });
}

TEST_CASE ("StudioController: plug-ins load with the input; a failing one is forgotten with an alert", "[app][studio-controller][plugin]")
{
    StudioFixture f;
    const gc::PluginReference gain { "VST3", "gain" };
    f.audio.scanResult = { { gain, "GC Test Gain", "Guitar Companion" } };

    f.studio->scanPlugins();
    CHECK (f.studio->isScanningPlugins());
    f.executor.drain();
    CHECK_FALSE (f.studio->isScanningPlugins());
    CHECK (f.audio.scans == 1);
    REQUIRE (f.studio->plugins().size() == 1);

    f.studio->loadPlugin (gain);
    CHECK (f.studio->settings().pluginID == std::optional<gc::PluginReference> (gain));
    CHECK (f.audio.loaded.empty()); // input off: loads when it opens
    CHECK_FALSE (f.studio->hasPlugin());
    CHECK (f.studio->pluginName() == std::optional<std::string> ("Guitar Companion – GC Test Gain"));

    f.studio->setInput (true);
    REQUIRE (f.audio.loaded.size() == 1);
    CHECK (f.audio.loaded[0] == std::optional<gc::PluginReference> (gain));
    CHECK (f.studio->hasPlugin());

    f.studio->loadPlugin (gc::PluginReference { "VST3", "broken" });
    CHECK_FALSE (f.studio->settings().pluginID.has_value());
    REQUIRE (f.app().alert().has_value());
    CHECK (f.app().alert()->message == "The plug-in could not be loaded.");

    f.studio->loadPlugin (std::nullopt);
    CHECK (f.audio.loaded.back() == std::nullopt);
    CHECK_FALSE (f.studio->hasPlugin());
}

TEST_CASE ("StudioController: practice sessions are recorded and the statistics refreshed", "[app][studio-controller][stats]")
{
    StudioFixture f;
    const auto song = f.loadedSong();
    f.studio->playbackStarted (song.id);
    f.clock = f.clock.adding (25);
    f.studio->playbackStopped();
    f.studio->finishSession();

    const auto sessions = f.app().manager().store().sessions();
    REQUIRE (sessions.size() == 1);
    CHECK (sessions[0].songID == std::optional<gc::Uuid> (song.id));
    CHECK (sessions[0].seconds == Approx (25));
    CHECK (f.studio->stats().totalSeconds == Approx (25));
}

TEST_CASE ("StudioController: it is the app's studio while it exists", "[app][studio-controller]")
{
    StudioFixture f;
    CHECK (&f.app().studioHooks() == f.studio.get());
    f.studio.reset();
    CHECK (dynamic_cast<gc::app::StudioController*> (&f.app().studioHooks()) == nullptr);
    CHECK_FALSE (f.app().studioHooks().isRecording());
}

TEST_CASE ("StudioController: listeners hear app changes that decide whether recording is possible", "[app][studio-controller]")
{
    StudioFixture f;
    int changes = 0;
    struct Counter final : gc::app::StudioController::Listener
    {
        int& n;
        explicit Counter (int& count) : n (count) {}
        void studioChanged() override { ++n; }
    } counter (changes);
    f.studio->addListener (&counter);
    f.loadedSong();
    CHECK (changes > 0);
    const auto afterLoad = changes;
    f.app().setLoop (gc::LoopRegion::make (1, 3));
    CHECK (changes > afterLoad);
    f.studio->removeListener (&counter);
}

TEST_CASE ("StudioController: a synthetic take lands where the song was at 75 % and -2 semitones", "[app][studio-controller][takes]")
{
    // Swift StudioModel.debugRecordSynthetic: a 50 ms burst `burstAt` capture
    // seconds into a take recorded without a device lands at
    // song time = song time at start + burstAt × speed.
    StudioFixture f;
    const auto song = f.loadedSong();
    f.app().setRate (0.75f);
    f.app().setPitch (-2);
    f.app().seek (1.0);
    f.executor.drain();

    const auto start = f.studio->recordSyntheticTake (3, 1);
    REQUIRE (start.has_value());
    CHECK (*start == Approx (1.0));
    CHECK (f.app().isPlaying()); // like a real take, it starts the transport
    CHECK (f.studio->isProcessingTake());
    f.executor.drain();
    CHECK_FALSE (f.studio->isProcessingTake());
    CHECK_FALSE (f.app().alert().has_value());

    const auto stored = f.stored (song.id);
    REQUIRE (stored.takes.size() == 1);
    CHECK (stored.takes[0].rate == Approx (0.75));
    const auto file = f.paths.songDirectory (song.id).getChildFile (stored.takes[0].fileName);
    REQUIRE (file.existsAsFile());
    CHECK (onset (file) == Approx (1.0 + 1.0 * 0.75).margin (0.003));
    CHECK (f.root.child ("tmp").findChildFiles (juce::File::findFiles, false).isEmpty());
}

TEST_CASE ("StudioController: no synthetic take while recording is blocked", "[app][studio-controller][takes]")
{
    StudioFixture f;
    CHECK_FALSE (f.studio->recordSyntheticTake (3, 1).has_value()); // no song loaded
    const auto song = f.loadedSong();
    f.app().setLoop (gc::LoopRegion::make (1.0, 2.0));
    CHECK_FALSE (f.studio->recordSyntheticTake (3, 1).has_value());
    f.executor.drain();
    CHECK (f.stored (song.id).takes.empty());
}

TEST_CASE ("StudioController: playing through the app transport counts as practice without an audio device", "[app][studio-controller][stats]")
{
    // The walkthrough reported week=0s: practice time follows the app's
    // transport and the wall clock, not rendered audio.
    StudioFixture f;
    const auto song = f.loadedSong();
    f.app().togglePlayback();
    REQUIRE (f.app().isPlaying());
    f.clock = f.clock.adding (15);
    f.app().stopPlayback();
    f.studio->finishSession();

    const auto sessions = f.app().manager().store().sessions();
    REQUIRE (sessions.size() == 1);
    CHECK (sessions[0].songID == std::optional<gc::Uuid> (song.id));
    CHECK (sessions[0].seconds == Approx (15));
    CHECK (f.studio->stats().totalSeconds == Approx (15));
}
