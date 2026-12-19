#pragma once

#include "gc/process/CancelToken.h"
#include "gc/worker/WorkerLaunch.h"
#include "gc/worker/WorkerProtocol.h"

#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace gc::worker
{
struct StageUpdate
{
    SeparationStage stage = SeparationStage::separating;
    bool operator== (const StageUpdate&) const = default;
};

struct ProgressUpdate
{
    double fraction = 0;
    SeparationStage stage = SeparationStage::separating;
    bool operator== (const ProgressUpdate&) const = default;
};

struct FinishedUpdate
{
    std::map<StemKind, juce::File> stems;
    double elapsed = 0;
    bool operator== (const FinishedUpdate&) const = default;
};

using SeparationUpdate = std::variant<StageUpdate, ProgressUpdate, FinishedUpdate>;

class WorkerClientError : public std::runtime_error
{
public:
    enum class Kind
    {
        launchFailed,
        workerExited,
        worker,
        cancelled,
        unexpectedResponse,
        /** The worker cannot transcribe, or the language is not supported. */
        transcriptionUnavailable
    };

    static WorkerClientError launchFailed (const std::string& why);
    static WorkerClientError workerExited (int status);
    static WorkerClientError worker (const std::string& code, const std::string& message);
    static WorkerClientError cancelled();
    static WorkerClientError unexpectedResponse();
    static WorkerClientError transcriptionUnavailable();

    Kind kind() const { return errorKind; }
    /** Exit status for `workerExited`. */
    int status() const { return exitStatus; }
    /** Error code for `worker` (e.g. `separation_failed`). */
    const std::string& code() const { return errorCode; }
    /** The worker's message (`worker`) or the launch reason (`launchFailed`). */
    const std::string& detail() const { return errorDetail; }

    bool operator== (const WorkerClientError& other) const
    {
        return errorKind == other.errorKind && exitStatus == other.exitStatus && errorCode == other.errorCode && errorDetail == other.errorDetail;
    }

private:
    WorkerClientError (Kind kind, const std::string& description, int status, std::string code, std::string detail);

    Kind errorKind;
    int exitStatus;
    std::string errorCode;
    std::string errorDetail;
};

/** The updates of one separation, consumed on any thread (the C++ stand-in for
    the Swift `AsyncThrowingStream`). */
class SeparationJob
{
public:
    explicit SeparationJob (std::string identifier) : jobID (std::move (identifier)) {}

    const std::string& id() const { return jobID; }

    /** Blocks until the next update. Returns `nullopt` after the job finished
        successfully; throws `WorkerClientError` when it failed, was cancelled
        or the worker exited. */
    std::optional<SeparationUpdate> next();

    /** Used by the client. */
    void push (SeparationUpdate update);
    void finish (std::optional<WorkerClientError> error = std::nullopt);

private:
    std::string jobID;
    std::mutex mutex;
    std::condition_variable changed;
    std::deque<SeparationUpdate> updates;
    bool finished = false;
    std::optional<WorkerClientError> failure;
};

/** Owns the worker child process. The process is launched lazily and
    relaunched after it exits, so a crash only fails the requests in flight
    (each with `workerExited`). Thread-safe; blocking calls wait on the
    calling thread while a reader thread routes the worker's events. */
class WorkerClient
{
public:
    explicit WorkerClient (WorkerLaunch launch);
    /** Shuts the worker down (see `shutdown`). */
    ~WorkerClient();

    WorkerClient (const WorkerClient&) = delete;
    WorkerClient& operator= (const WorkerClient&) = delete;

    const WorkerLaunch& launch() const;

    /** @throws WorkerClientError */
    WorkerInfo hello();
    /** @throws WorkerClientError */
    std::vector<SeparationModel> listModels();

    /** Checks the language and the worker's transcription capability first.
        Cancelling `cancel` sends `cancel` to the worker and makes this call
        throw `cancelled` at once, without waiting for the worker.
        @throws WorkerClientError */
    std::vector<TranscribedWord> transcribe (const juce::File& input, const std::string& language,
                                             const process::CancelToken& cancel = {});

    /** Starts a separation; a launch or write failure ends the job with that error. */
    std::shared_ptr<SeparationJob> separate (const juce::File& input, const juce::File& outputDir, const std::string& modelID);

    /** Asks the worker to cancel a running job (ignored when it is not running). */
    void cancel (const std::string& jobID);

    bool isRunning() const;

    /** Sends `shutdown`, waits up to 3 s for the worker to exit and kills it
        otherwise. A later request launches it again. */
    void shutdown();

private:
    struct Core;
    std::shared_ptr<Core> core;
};
} // namespace gc::worker
