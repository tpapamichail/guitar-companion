#include "gc/worker/WorkerClient.h"

#include "gc/process/ChildProcess.h"
#include "gc/support/Uuid.h"
#include "gc/worker/LineBuffer.h"

#include <algorithm>
#include <chrono>
#include <future>
#include <map>
#include <thread>

namespace gc::worker
{
//==============================================================================
WorkerClientError::WorkerClientError (Kind kind, const std::string& description, int status, std::string code, std::string detail)
    : std::runtime_error (description), errorKind (kind), exitStatus (status), errorCode (std::move (code)), errorDetail (std::move (detail))
{
}

WorkerClientError WorkerClientError::launchFailed (const std::string& why)
{
    return { Kind::launchFailed, "The separation worker could not be started: " + why, 0, {}, why };
}

WorkerClientError WorkerClientError::workerExited (int status)
{
    return { Kind::workerExited, "The separation worker stopped unexpectedly (status " + std::to_string (status) + ").", status, {}, {} };
}

WorkerClientError WorkerClientError::worker (const std::string& code, const std::string& message)
{
    return { Kind::worker, "Separation failed (" + code + "): " + message, 0, code, message };
}

WorkerClientError WorkerClientError::cancelled() { return { Kind::cancelled, "Separation was cancelled.", 0, {}, {} }; }

WorkerClientError WorkerClientError::unexpectedResponse()
{
    return { Kind::unexpectedResponse, "The separation worker sent an unexpected response.", 0, {}, {} };
}

WorkerClientError WorkerClientError::transcriptionUnavailable()
{
    return { Kind::transcriptionUnavailable, "Lyrics transcription is not available with this worker.", 0, {}, {} };
}

//==============================================================================
std::optional<SeparationUpdate> SeparationJob::next()
{
    std::unique_lock lock (mutex);
    changed.wait (lock, [this] { return ! updates.empty() || finished; });
    if (! updates.empty())
    {
        auto update = std::move (updates.front());
        updates.pop_front();
        return update;
    }
    if (failure)
        throw *failure;
    return std::nullopt;
}

void SeparationJob::push (SeparationUpdate update)
{
    {
        const std::scoped_lock lock (mutex);
        if (finished)
            return;
        updates.push_back (std::move (update));
    }
    changed.notify_all();
}

void SeparationJob::finish (std::optional<WorkerClientError> error)
{
    {
        const std::scoped_lock lock (mutex);
        if (finished)
            return;
        finished = true;
        failure = std::move (error);
    }
    changed.notify_all();
}

//==============================================================================
namespace
{
std::string newID() { return Uuid::random().lowerString(); }

/** One launched worker process and the thread that reads its stdout. */
struct Session
{
    std::unique_ptr<process::ChildProcess> process;
    std::thread reader;
    bool exited = false; // guarded by Core::mutex
    int status = 0;
};
} // namespace

struct WorkerClient::Core
{
    explicit Core (WorkerLaunch l) : launch (std::move (l)) {}

    const WorkerLaunch launch;

    std::mutex lifecycle; // serialises launching and shutting down
    mutable std::mutex mutex; // guards everything below
    std::shared_ptr<Session> session;
    std::map<std::string, std::promise<WorkerEvent>> oneShots;
    std::map<std::string, std::shared_ptr<SeparationJob>> jobs;

    //==========================================================================
    std::shared_ptr<Session> launchIfNeeded()
    {
        const std::scoped_lock life (lifecycle);
        {
            const std::scoped_lock lock (mutex);
            if (session && ! session->exited)
                return session;
        }
        retire();

        auto next = std::make_shared<Session>();
        try
        {
            next->process = std::make_unique<process::ChildProcess> (launch.processSpec());
        }
        catch (const process::ProcessError& error)
        {
            throw WorkerClientError::launchFailed (error.what());
        }
        {
            const std::scoped_lock lock (mutex);
            session = next;
        }
        next->reader = std::thread ([this, raw = next.get()] { read (*raw); });
        return next;
    }

    /** Joins the reader of an exited session (call with `lifecycle` held). */
    void retire()
    {
        std::shared_ptr<Session> old;
        {
            const std::scoped_lock lock (mutex);
            old = session;
        }
        if (old && old->reader.joinable())
            old->reader.join();
    }

    void read (Session& owner)
    {
        LineBuffer buffer;
        for (auto chunk = owner.process->readOutput(); ! chunk.empty(); chunk = owner.process->readOutput())
            for (const auto& line : buffer.append (chunk))
                route (decodeEvent (line));
        const auto status = owner.process->waitForExit (-1).value_or (-1);
        exited (owner, status);
    }

    void exited (Session& owner, int status)
    {
        std::map<std::string, std::promise<WorkerEvent>> failedOneShots;
        std::map<std::string, std::shared_ptr<SeparationJob>> failedJobs;
        {
            const std::scoped_lock lock (mutex);
            owner.exited = true;
            owner.status = status;
            if (session.get() != &owner)
                return;
            failedOneShots.swap (oneShots);
            failedJobs.swap (jobs);
        }
        const auto error = WorkerClientError::workerExited (status);
        for (auto& [id, promise] : failedOneShots)
            promise.set_exception (std::make_exception_ptr (error));
        for (auto& [id, job] : failedJobs)
            job->finish (error);
    }

    void route (const WorkerEvent& event)
    {
        const auto id = requestID (event);
        if (! id || std::holds_alternative<AcceptedEvent> (event))
            return;

        std::optional<std::promise<WorkerEvent>> oneShot;
        std::shared_ptr<SeparationJob> job;
        {
            const std::scoped_lock lock (mutex);
            if (const auto found = oneShots.find (*id); found != oneShots.end())
            {
                oneShot = std::move (found->second);
                oneShots.erase (found);
            }
            else if (const auto running = jobs.find (*id); running != jobs.end())
            {
                job = running->second;
                const bool terminal = std::holds_alternative<ResultEvent> (event) || std::holds_alternative<ErrorEvent> (event)
                                      || std::holds_alternative<CancelledEvent> (event);
                if (terminal)
                    jobs.erase (running);
            }
        }

        if (oneShot)
        {
            if (const auto* error = std::get_if<ErrorEvent> (&event))
                oneShot->set_exception (std::make_exception_ptr (WorkerClientError::worker (error->code, error->message)));
            else
                oneShot->set_value (event);
            return;
        }
        if (! job)
            return;
        if (const auto* status = std::get_if<StatusEvent> (&event))
            job->push (StageUpdate { status->stage });
        else if (const auto* progress = std::get_if<ProgressEvent> (&event))
            job->push (ProgressUpdate { progress->fraction, progress->stage });
        else if (const auto* result = std::get_if<ResultEvent> (&event))
        {
            job->push (FinishedUpdate { result->stems, result->elapsed });
            job->finish();
        }
        else if (const auto* error = std::get_if<ErrorEvent> (&event))
            job->finish (WorkerClientError::worker (error->code, error->message));
        else if (std::holds_alternative<CancelledEvent> (event))
            job->finish (WorkerClientError::cancelled());
    }

    //==========================================================================
    static std::string encode (const WorkerRequest& request)
    {
        try
        {
            return request.encodedLine();
        }
        catch (const std::runtime_error& error)
        {
            throw WorkerClientError::launchFailed (error.what());
        }
    }

    /** Registers a one-shot and sends the request; the future throws on error. */
    std::future<WorkerEvent> start (const WorkerRequest& request)
    {
        const auto line = encode (request);
        const auto owner = launchIfNeeded();
        std::future<WorkerEvent> answer;
        {
            const std::scoped_lock lock (mutex);
            if (owner->exited)
                throw WorkerClientError::workerExited (owner->status);
            answer = oneShots[request.id].get_future();
        }
        if (! owner->process->write (line))
        {
            const std::scoped_lock lock (mutex);
            // Unless the reader already failed it with workerExited.
            if (oneShots.erase (request.id) > 0)
                throw WorkerClientError::launchFailed ("cannot write to worker");
        }
        return answer;
    }

    WorkerEvent request (const WorkerRequest& request) { return start (request).get(); }

    /** Fails a pending one-shot with `cancelled`; false when it already ended. */
    bool abandon (const std::string& id)
    {
        std::optional<std::promise<WorkerEvent>> pending;
        {
            const std::scoped_lock lock (mutex);
            const auto found = oneShots.find (id);
            if (found == oneShots.end())
                return false;
            pending = std::move (found->second);
            oneShots.erase (found);
        }
        pending->set_exception (std::make_exception_ptr (WorkerClientError::cancelled()));
        return true;
    }

    void sendIfRunning (const WorkerRequest& request)
    {
        std::shared_ptr<Session> owner;
        {
            const std::scoped_lock lock (mutex);
            if (! session || session->exited)
                return;
            owner = session;
        }
        owner->process->write (encode (request));
    }

    bool running() const
    {
        const std::scoped_lock lock (mutex);
        return session && ! session->exited;
    }

    void shutdown()
    {
        const std::scoped_lock life (lifecycle);
        std::shared_ptr<Session> owner;
        {
            const std::scoped_lock lock (mutex);
            owner = session;
        }
        if (! owner)
            return;
        if (running())
        {
            owner->process->write (WorkerRequest::shutdown (newID()).encodedLine());
            for (int i = 0; i < 30 && running(); ++i)
                std::this_thread::sleep_for (std::chrono::milliseconds (100));
            if (running())
                owner->process->kill();
        }
        if (owner->reader.joinable())
            owner->reader.join();
    }
};

//==============================================================================
WorkerClient::WorkerClient (WorkerLaunch launch) : core (std::make_shared<Core> (std::move (launch))) {}

WorkerClient::~WorkerClient() { core->shutdown(); }

const WorkerLaunch& WorkerClient::launch() const { return core->launch; }

WorkerInfo WorkerClient::hello()
{
    const auto event = core->request (WorkerRequest::hello (newID()));
    if (const auto* hello = std::get_if<HelloEvent> (&event))
        return hello->info;
    throw WorkerClientError::unexpectedResponse();
}

std::vector<SeparationModel> WorkerClient::listModels()
{
    const auto event = core->request (WorkerRequest::listModels (newID()));
    if (const auto* models = std::get_if<ModelsEvent> (&event))
        return models->models;
    throw WorkerClientError::unexpectedResponse();
}

std::vector<TranscribedWord> WorkerClient::transcribe (const juce::File& input, const std::string& language, const process::CancelToken& cancel)
{
    const auto& languages = transcriptionLanguages();
    if (std::find (languages.begin(), languages.end(), language) == languages.end() || ! hello().supportsTranscription)
        throw WorkerClientError::transcriptionUnavailable();
    if (cancel.isCancelled())
        throw WorkerClientError::cancelled();

    const auto id = newID();
    auto answer = core->start (WorkerRequest::transcribe (id, input, language));
    cancel.onCancel ([weak = std::weak_ptr<Core> (core), id]
                     {
                         if (const auto strong = weak.lock(); strong && strong->abandon (id))
                             strong->sendIfRunning (WorkerRequest::cancel (id));
                     });
    const auto event = answer.get();
    if (cancel.isCancelled())
        throw WorkerClientError::cancelled();
    if (const auto* transcription = std::get_if<TranscriptionEvent> (&event))
        return transcription->words;
    throw WorkerClientError::unexpectedResponse();
}

std::shared_ptr<SeparationJob> WorkerClient::separate (const juce::File& input, const juce::File& outputDir, const std::string& modelID)
{
    const auto id = newID();
    auto job = std::make_shared<SeparationJob> (id);
    try
    {
        const auto line = Core::encode (WorkerRequest::separate (id, input, outputDir, modelID));
        const auto owner = core->launchIfNeeded();
        {
            const std::scoped_lock lock (core->mutex);
            if (owner->exited)
                throw WorkerClientError::workerExited (owner->status);
            core->jobs[id] = job;
        }
        if (! owner->process->write (line))
        {
            const std::scoped_lock lock (core->mutex);
            if (core->jobs.erase (id) > 0)
                throw WorkerClientError::launchFailed ("cannot write to worker");
        }
    }
    catch (const WorkerClientError& error)
    {
        job->finish (error);
    }
    return job;
}

void WorkerClient::cancel (const std::string& jobID) { core->sendIfRunning (WorkerRequest::cancel (jobID)); }

bool WorkerClient::isRunning() const { return core->running(); }

void WorkerClient::shutdown() { core->shutdown(); }
} // namespace gc::worker
