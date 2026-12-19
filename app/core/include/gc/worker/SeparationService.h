#pragma once

#include "gc/domain/PracticePreset.h"
#include "gc/domain/Song.h"
#include "gc/library/AppPaths.h"
#include "gc/library/LibraryStore.h"
#include "gc/process/CancelToken.h"
#include "gc/worker/WorkerClient.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace gc::worker
{
/** What the app needs from the worker. `ClientConnection` forwards to a real
    `WorkerClient`; tests can stand in an in-process fake. Implementations must
    be thread-safe: the app calls them from background threads. */
class WorkerConnection
{
public:
    virtual ~WorkerConnection() = default;

    /** @throws WorkerClientError */
    virtual WorkerInfo hello() = 0;
    /** @throws WorkerClientError */
    virtual std::vector<SeparationModel> listModels() = 0;
    /** @throws WorkerClientError */
    virtual std::vector<TranscribedWord> transcribe (const juce::File& input, const std::string& language,
                                                     const process::CancelToken& cancel) = 0;
    virtual std::shared_ptr<SeparationJob> separate (const juce::File& input, const juce::File& outputDir,
                                                     const std::string& modelID) = 0;
    virtual void cancel (const std::string& jobID) = 0;
};

/** A `WorkerConnection` that owns a `WorkerClient` (the worker child process). */
class ClientConnection final : public WorkerConnection
{
public:
    explicit ClientConnection (WorkerLaunch launch) : client (std::move (launch)) {}

    WorkerInfo hello() override { return client.hello(); }
    std::vector<SeparationModel> listModels() override { return client.listModels(); }
    std::vector<TranscribedWord> transcribe (const juce::File& input, const std::string& language,
                                             const process::CancelToken& cancel) override
    {
        return client.transcribe (input, language, cancel);
    }
    std::shared_ptr<SeparationJob> separate (const juce::File& input, const juce::File& outputDir,
                                             const std::string& modelID) override
    {
        return client.separate (input, outputDir, modelID);
    }
    void cancel (const std::string& jobID) override { client.cancel (jobID); }

    WorkerClient& workerClient() { return client; }

private:
    WorkerClient client;
};

/** Runs a separation job for a library song and records the result (port of
    the Swift `SeparationService`). Blocking: call it off the message thread.

    The stems go into a fresh `stems/<lower-uuid>/` folder of the song; after a
    successful job the song (re-read from the store, so edits made meanwhile
    survive) gets the new stems, the separation record and an initial mix, and
    the previous `stems/…` folders are removed. A failed or cancelled job
    leaves the stored song untouched. */
class SeparationService
{
public:
    using UpdateHandler = std::function<void (const SeparationUpdate&)>;

    /** The connection and the store are referenced and must outlive the service. */
    SeparationService (WorkerConnection& connection, LibraryStore& store, AppPaths paths);

    /** `onUpdate` is called on the calling thread for every update. Cancelling
        `cancel` cancels the worker job.
        @throws WorkerClientError (`cancelled` after a cancellation,
                `unexpectedResponse` when the job ended without a result),
                LibraryStoreError, std::runtime_error for file system errors. */
    Song separate (const Song& song, const SeparationModel& model, QualityTier quality,
                   PracticePreset initialPreset = PracticePreset::originalMix, const UpdateHandler& onUpdate = {},
                   const process::CancelToken& cancel = {}) const;

private:
    WorkerConnection& connection;
    LibraryStore& store;
    AppPaths paths;
};
} // namespace gc::worker
