// Test doubles for StudioController: an in-memory StudioAudio (no device) and a
// fixture that puts a StudioController on top of the AppController fixture.
#pragma once

#include "AppControllerTestSupport.h"
#include "gc/app/StudioController.h"
#include "gc/persist/SettingsStore.h"

#include <stdexcept>

namespace gc::test
{
/** A guitar input that only counts what the session asks of it. */
class FakeSessionInput final : public studio::SessionInput
{
public:
    explicit FakeSessionInput (bool failToStart) : failing (failToStart) {}

    void start() override
    {
        if (failing)
            throw std::runtime_error ("The input device is busy.");
        ++starts;
    }
    void stop() override { ++stops; }
    void detachCapture() override { ++captureDetaches; }
    void detachTuner() override { ++tunerDetaches; }

    bool failing;
    int starts = 0, stops = 0, captureDetaches = 0, tunerDetaches = 0;
};

/** StudioAudio without a device: the test plays the audio thread's part by
    appending capture to the attached recorder itself. */
class FakeStudioAudio final : public app::StudioAudio
{
public:
    explicit FakeStudioAudio (audio::PlaybackEngine& engine) : player (engine) {}

    std::vector<app::StudioInputDevice> inputDevices() override { return devices; }
    std::string defaultInputName() override { return defaultInput; }
    void apply (const RigSettings& settings) override { applied.push_back (settings); }

    std::shared_ptr<studio::SessionInput> makeInput() override
    {
        auto made = std::make_shared<FakeSessionInput> (failInput);
        inputs.push_back (made);
        return made;
    }

    double monitoringLatency() override { return latencySeconds; }

    std::vector<studio::TunerStream::Update> pollTuner() override { return std::exchange (tunerUpdates, {}); }

    double captureSampleRate() override { return rate; }

    std::optional<studio::TakeAlignment> takeAlignment (double userCorrectionSeconds) override
    {
        if (! player.isPlaying())
            return std::nullopt;
        studio::TakeAlignment alignment;
        alignment.sampleRate = rate;
        alignment.startSample = clock;
        alignment.songTimeAtStart = player.currentTime();
        alignment.rate = player.rate();
        alignment.inputLatencySamples = inputLatency;
        alignment.outputLatencySamples = outputLatency;
        alignment.userCorrectionSeconds = userCorrectionSeconds;
        alignments.push_back (alignment);
        return alignment;
    }

    void attachRecorder (std::shared_ptr<studio::TakeRecorder> r) override { recorder = std::move (r); }
    void detachRecorder() override
    {
        recorder.reset();
        ++detaches;
    }

    std::vector<app::StudioPlugin> plugins() override { return pluginList; }
    void scanPlugins() override
    {
        ++scans;
        pluginList = scanResult;
    }
    void loadPlugin (const std::optional<PluginReference>& reference) override
    {
        if (reference && reference->identifier == "broken")
            throw std::runtime_error ("The plug-in could not be loaded.");
        loaded.push_back (reference);
        inserted = reference.has_value();
    }
    bool hasPlugin() override { return inserted; }

    /** Capture `frames` of a mono signal starting at capture sample `start`. */
    void capture (juce::int64 start, int frames, const std::function<float (juce::int64)>& signal)
    {
        REQUIRE (recorder != nullptr);
        std::vector<float> samples (static_cast<std::size_t> (frames));
        for (int i = 0; i < frames; ++i)
            samples[static_cast<std::size_t> (i)] = signal (start + i);
        const float* channels[] = { samples.data() };
        recorder->append (channels, 1, frames, start);
    }

    audio::PlaybackEngine& player;
    std::vector<app::StudioInputDevice> devices { { "GC Test Input", 2 }, { "GC Test Mic", 1 } };
    std::string defaultInput = "GC Test Input";
    std::vector<RigSettings> applied;
    std::vector<std::shared_ptr<FakeSessionInput>> inputs;
    bool failInput = false;
    double latencySeconds = 0.0075;
    std::vector<studio::TunerStream::Update> tunerUpdates;
    double rate = 48000;
    juce::int64 clock = 4800;
    int inputLatency = 32, outputLatency = 64;
    std::vector<studio::TakeAlignment> alignments;
    std::shared_ptr<studio::TakeRecorder> recorder;
    int detaches = 0;
    std::vector<app::StudioPlugin> pluginList, scanResult;
    int scans = 0;
    std::vector<std::optional<PluginReference>> loaded;
    bool inserted = false;
};

/** AppController + StudioController on a temporary library, fake audio, manual executor. */
struct StudioFixture : AppFixture
{
    persist::SettingsStore settings { root.child ("settings.json") };
    FakeStudioAudio audio { engine };
    Date clock = Date::fromUnix (1'750'000'000);
    bool microphoneGranted = true;
    std::unique_ptr<app::StudioController> studio;

    explicit StudioFixture (std::function<void (persist::SettingsStore&)> prepare = {})
    {
        if (prepare)
            prepare (settings);
        studio = std::make_unique<app::StudioController> (app(), audio, &settings, executor, options());
        executor.drain();
    }

    ~StudioFixture()
    {
        studio.reset();
        executor.drainMain();
    }

    app::StudioController::Options options()
    {
        app::StudioController::Options o;
        o.requestMicrophone = [this] (std::function<void (bool)> answer) { answer (microphoneGranted); };
        o.now = [this] { return clock; };
        o.temporaryDirectory = root.child ("tmp");
        return o;
    }

    /** A separated song, loaded into the player. */
    Song loadedSong (double seconds = 6)
    {
        auto song = addSeparatedSong ({ StemKind::vocals, StemKind::instrumental }, "Separated", seconds);
        app().loadPlayer (song);
        executor.drain();
        REQUIRE (app().loadedSongID() == std::optional<Uuid> (song.id));
        return song;
    }
};
} // namespace gc::test
