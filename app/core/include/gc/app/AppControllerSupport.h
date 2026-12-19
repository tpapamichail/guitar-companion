#pragma once

#include "gc/support/Uuid.h"

#include <juce_core/juce_core.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>

/* The seams of gc::app::AppController: where its work runs, and the parts of
   the app that live in other packages (the guitar studio, the audio device). */
namespace gc::app
{
/** Where the controller's work runs. `background` work may block (worker
    requests, analysis, rendering, export); `post` and `postAfter` run on the
    message thread, in order. The app uses `ThreadPoolExecutor`; tests drive a
    manual executor so every step is deterministic. */
class Executor
{
public:
    virtual ~Executor() = default;

    virtual void background (std::function<void()> work) = 0;
    virtual void post (std::function<void()> work) = 0;
    /** Runs `work` on the message thread after `milliseconds`. */
    virtual void postAfter (int milliseconds, std::function<void()> work) = 0;
    /** Blocks until every background task has finished (used on shutdown,
        after the controller cancelled its work). */
    virtual void waitForBackgroundWork() = 0;
};

/** Background work on a `juce::ThreadPool`; message-thread work through
    `juce::MessageManager::callAsync` / `juce::Timer::callAfterDelay`. */
class ThreadPoolExecutor final : public Executor
{
public:
    explicit ThreadPoolExecutor (int threads = 4);
    ~ThreadPoolExecutor() override;

    void background (std::function<void()> work) override;
    void post (std::function<void()> work) override;
    void postAfter (int milliseconds, std::function<void()> work) override;
    void waitForBackgroundWork() override;

private:
    juce::ThreadPool pool;
};

/** The guitar studio as the controller sees it (StudioController, WP17).
    The defaults describe "no studio": nothing records, nothing is tracked. */
class StudioHooks
{
public:
    virtual ~StudioHooks() = default;

    virtual void stopRecording() {}
    /** Ends the practice session being tracked (song change, unload, quit). */
    virtual void finishSession() {}
    virtual void playbackStarted (const Uuid& songID) { juce::ignoreUnused (songID); }
    virtual void playbackStopped() {}
    virtual void refreshStats() {}
    virtual bool isRecording() const { return false; }
    virtual bool isProcessingTake() const { return false; }
    /** `StudioModel.recordingBlockReason != nil`. */
    virtual bool isRecordingBlocked() const { return true; }
    /** Why recording is blocked, for the transport's banner and tooltip
        (`StudioModel.recordingBlockReason`, already translated); none when unknown. */
    virtual std::optional<std::string> recordingBlockReason() const { return std::nullopt; }
    virtual void toggleRecording() {}
    /** The guitar input (and its monitoring) is open (`StudioModel.isInputOn`). */
    virtual bool isInputOn() const { return false; }
    virtual void setInput (bool on) { juce::ignoreUnused (on); }
};

/** The audio device that renders the playback engine (the audio host, WP9).
    Told when a song is loaded so it can open the device at the song's rate. */
class AudioOutput
{
public:
    virtual ~AudioOutput() = default;
    virtual void songLoaded (double sampleRate) = 0;
    virtual void songUnloaded() = 0;
};
} // namespace gc::app
