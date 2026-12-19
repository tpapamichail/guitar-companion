// Test doubles for AppController: a manual executor (every background task and
// every message-thread task runs only when the test says so), an in-process
// worker that writes real stems, and a fixture that wires them up.
#pragma once

#include "../domain/SampleSong.h"
#include "../library/LibraryTestSupport.h"
#include "gc/app/AppController.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <deque>
#include <map>
#include <mutex>
#include <set>

namespace gc::test
{
class ManualExecutor final : public app::Executor
{
public:
    void background (std::function<void()> work) override { backgroundQueue.push_back (std::move (work)); }
    void post (std::function<void()> work) override { mainQueue.push_back (std::move (work)); }
    void postAfter (int milliseconds, std::function<void()> work) override
    {
        delayed.emplace (now + milliseconds, std::move (work));
    }
    void waitForBackgroundWork() override
    {
        while (! backgroundQueue.empty())
            runOneBackground();
    }

    bool runOneBackground()
    {
        if (backgroundQueue.empty())
            return false;
        auto work = std::move (backgroundQueue.front());
        backgroundQueue.pop_front();
        work();
        return true;
    }

    bool runOneMain()
    {
        if (mainQueue.empty())
            return false;
        auto work = std::move (mainQueue.front());
        mainQueue.pop_front();
        work();
        return true;
    }

    /** Runs background and message-thread work until both queues are empty (timers excluded). */
    void drain()
    {
        for (int guard = 0; guard < 10000; ++guard)
        {
            if (runOneBackground())
                continue;
            if (runOneMain())
                continue;
            return;
        }
        FAIL ("the executor did not settle");
    }

    /** Runs only the message-thread queue (background work stays pending). */
    void drainMain()
    {
        while (runOneMain())
        {
        }
    }

    /** Moves the clock and runs due timers, then drains. */
    void advance (int milliseconds)
    {
        now += milliseconds;
        while (! delayed.empty() && delayed.begin()->first <= now)
        {
            auto work = std::move (delayed.begin()->second);
            delayed.erase (delayed.begin());
            work();
            drain();
        }
        drain();
    }

    std::size_t pendingBackground() const { return backgroundQueue.size(); }
    std::size_t pendingTimers() const { return delayed.size(); }

private:
    std::deque<std::function<void()>> backgroundQueue, mainQueue;
    std::multimap<long long, std::function<void()>> delayed;
    long long now = 0;
};

/** Writes a float WAV with `sample(frame)` on both channels. */
inline void writeSignal (const juce::File& file, double seconds, const std::function<float (int)>& sample,
                         double sampleRate = 44100)
{
    file.getParentDirectory().createDirectory();
    file.deleteFile();
    const auto frames = static_cast<int> (seconds * sampleRate);
    juce::AudioBuffer<float> buffer (2, frames);
    for (int i = 0; i < frames; ++i)
    {
        buffer.setSample (0, i, sample (i));
        buffer.setSample (1, i, sample (i));
    }
    juce::WavAudioFormat format;
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
    auto writer = format.createWriterFor (stream, juce::AudioFormatWriterOptions()
                                                      .withSampleRate (sampleRate)
                                                      .withNumChannels (2)
                                                      .withBitsPerSample (32)
                                                      .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    if (writer == nullptr || ! writer->writeFromAudioSampleBuffer (buffer, 0, frames))
        throw std::runtime_error ("cannot write signal");
}

/** A 120 BPM click (drums) or a steady tone (anything else). */
inline std::function<float (int)> stemSignal (StemKind kind, float level = 0.3f)
{
    if (kind == StemKind::drums)
        return [level] (int i) {
            const auto inBeat = i % 22050;
            return inBeat < 400 ? level * std::sin (static_cast<float> (inBeat) * 0.3f) : 0.0f;
        };
    const auto frequency = kind == StemKind::vocals ? 440.0f : 220.0f;
    return [level, frequency] (int i) {
        return level * std::sin (2.0f * juce::MathConstants<float>::pi * frequency * static_cast<float> (i) / 44100.0f);
    };
}

worker::SeparationModel inline fakeModel (std::string id, SeparationMode mode, std::vector<StemKind> stems,
                                          std::vector<QualityTier> tiers)
{
    worker::SeparationModel model;
    model.id = std::move (id);
    model.displayName = "Model " + model.id;
    model.architecture = "Fake";
    model.mode = mode;
    model.stems = std::move (stems);
    model.qualityTiers = std::move (tiers);
    model.isInstalled = true;
    return model;
}

/** An in-process worker. Separation behaviour by model id prefix:
    "fail…" ends with a worker error, "hold…" stays open until cancelled,
    anything else writes `seconds` of real stems and finishes. */
class FakeWorker final : public worker::WorkerConnection
{
public:
    std::vector<worker::SeparationModel> catalog {
        fakeModel ("vocals-balanced", SeparationMode::vocals, { StemKind::vocals, StemKind::instrumental },
                   { QualityTier::balanced }),
        fakeModel ("vocals-max", SeparationMode::vocals, { StemKind::vocals, StemKind::instrumental },
                   { QualityTier::max }),
        fakeModel ("band6-max", SeparationMode::band6,
                   { StemKind::vocals, StemKind::drums, StemKind::bass, StemKind::guitar, StemKind::piano, StemKind::other },
                   { QualityTier::max }),
    };
    double seconds = 6;
    /** `hello.devices` (e.g. "cuda:0", "cpu"). */
    std::vector<std::string> devices { "cpu" };
    std::optional<worker::WorkerClientError> helloError;
    std::vector<worker::TranscribedWord> words;
    std::optional<worker::WorkerClientError> transcribeError;

    std::mutex mutex;
    int helloCalls = 0, listCalls = 0;
    std::vector<std::string> cancelled;
    std::vector<std::pair<juce::File, std::string>> transcriptions;
    std::map<std::string, std::shared_ptr<worker::SeparationJob>> open;

    worker::WorkerInfo hello() override
    {
        const std::scoped_lock lock (mutex);
        ++helloCalls;
        if (helloError)
            throw *helloError;
        worker::WorkerInfo info;
        info.protocolVersion = 1;
        info.device = "cpu";
        info.devices = devices;
        info.supportsTranscription = true;
        return info;
    }

    std::vector<worker::SeparationModel> listModels() override
    {
        const std::scoped_lock lock (mutex);
        ++listCalls;
        return catalog;
    }

    std::vector<worker::TranscribedWord> transcribe (const juce::File& input, const std::string& language,
                                                     const process::CancelToken& cancel) override
    {
        const std::scoped_lock lock (mutex);
        transcriptions.emplace_back (input, language);
        if (cancel.isCancelled())
            throw worker::WorkerClientError::cancelled();
        if (transcribeError)
            throw *transcribeError;
        return words;
    }

    std::shared_ptr<worker::SeparationJob> separate (const juce::File&, const juce::File& outputDir,
                                                     const std::string& modelID) override
    {
        auto job = std::make_shared<worker::SeparationJob> (Uuid::random().lowerString());
        job->push (worker::StageUpdate { worker::SeparationStage::loadingModel });
        job->push (worker::ProgressUpdate { 0.5, worker::SeparationStage::separating });
        if (modelID.starts_with ("fail"))
        {
            job->finish (worker::WorkerClientError::worker ("separation_failed", "boom"));
            return job;
        }
        if (modelID.starts_with ("hold"))
        {
            const std::scoped_lock lock (mutex);
            open[job->id()] = job;
            return job;
        }
        std::vector<StemKind> stems;
        for (const auto& model : catalog)
            if (model.id == modelID)
                stems = model.stems;
        worker::FinishedUpdate finished;
        outputDir.createDirectory();
        for (auto kind : stems)
        {
            const auto file = outputDir.getChildFile (juce::String (std::string (toString (kind))) + ".wav");
            writeSignal (file, seconds, stemSignal (kind));
            finished.stems[kind] = file;
        }
        finished.elapsed = 1.5;
        job->push (worker::StageUpdate { worker::SeparationStage::finalizing });
        job->push (finished);
        job->finish();
        return job;
    }

    void cancel (const std::string& jobID) override
    {
        std::shared_ptr<worker::SeparationJob> job;
        {
            const std::scoped_lock lock (mutex);
            cancelled.push_back (jobID);
            if (auto found = open.find (jobID); found != open.end())
            {
                job = found->second;
                open.erase (found);
            }
        }
        if (job)
            job->finish (worker::WorkerClientError::cancelled());
    }
};

/** A controller on a temporary library with the fake worker and the manual executor. */
struct AppFixture
{
    TempDir root;
    AppPaths paths { root.file() };
    ManualExecutor executor;
    audio::PlaybackEngine engine;
    std::shared_ptr<FakeWorker> worker = std::make_shared<FakeWorker>();
    std::vector<worker::WorkerOptions> factoryCalls;
    std::unique_ptr<app::AppController> controller;

    explicit AppFixture (std::function<void (app::AppController::Options&)> configure = {}, bool withWorker = true)
    {
        app::AppController::Options options;
        if (withWorker)
            options.workerFactory = [this] (const worker::WorkerOptions& o) -> std::shared_ptr<worker::WorkerConnection> {
                factoryCalls.push_back (o);
                return worker;
            };
        options.ffmpeg = [] { return std::optional<std::vector<std::string>> {}; };
        options.ytDlp = [] { return std::optional<std::vector<std::string>> {}; };
        options.lyricsTransport = [] (const LyricsRequest&) -> LyricsResponse { throw std::runtime_error ("offline"); };
        options.temporaryDirectory = root.child ("tmp");
        if (configure)
            configure (options);
        controller = std::make_unique<app::AppController> (paths, engine, executor, std::move (options));
        executor.drain();
    }

    ~AppFixture()
    {
        controller.reset();
        executor.drainMain();
    }

    app::AppController& app() { return *controller; }

    /** A song in the library with a real source file. */
    Song addSong (const std::string& title = "Test Song", double seconds = 6)
    {
        auto song = sampleSong (title);
        song.durationSeconds = seconds;
        writeSignal (paths.songDirectory (song.id).getChildFile ("source.wav"), seconds, stemSignal (StemKind::other));
        controller->manager().store().upsert (song);
        controller->reloadSongs();
        return song;
    }

    /** A song with real stems in `stems/<id>/` (and a matching mixer). */
    Song addSeparatedSong (std::vector<StemKind> kinds = { StemKind::vocals, StemKind::instrumental },
                           const std::string& title = "Separated", double seconds = 6)
    {
        auto song = addSong (title, seconds);
        const auto folder = "stems/" + Uuid::random().lowerString();
        for (auto kind : kinds)
        {
            const auto relative = folder + "/" + std::string (toString (kind)) + ".wav";
            writeSignal (paths.songDirectory (song.id).getChildFile (relative), seconds, stemSignal (kind));
            song.stems[kind] = relative;
        }
        controller->manager().store().upsert (song);
        controller->reloadSongs();
        return song;
    }

    Song stored (const Uuid& id)
    {
        for (const auto& song : controller->manager().store().allSongs())
            if (song.id == id)
                return song;
        FAIL ("song not stored");
        return {};
    }
};
} // namespace gc::test
