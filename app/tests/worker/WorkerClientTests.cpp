// Port of WorkerClientTests.swift and the client parts of TranscriptionTests.swift
// (`readsTranscribedWordsFromWorkerWithUnicodeAndSpaces`,
// `cancelledTranscriptionDoesNotLeaveAWaitingCaller`), against the stub worker.
#include <catch2/catch_test_macros.hpp>

#include "../process/TestPython.h"
#include "gc/worker/WorkerClient.h"

#include <atomic>
#include <chrono>
#include <future>
#include <thread>

using namespace gc::worker;
using gc::StemKind;

namespace
{
juce::File fixture (const char* name) { return juce::File (GC_TEST_FIXTURES_DIR).getChildFile (name); }

WorkerLaunch stubLaunch()
{
    const auto python = gc::test::python();
    if (! python)
        SKIP ("No Python 3 interpreter found (set GC_TEST_PYTHON)");
    std::vector<std::string> arguments { "-I" };
#if JUCE_WINDOWS
    // Like WorkerLocator: without UTF-8 mode Windows Python decodes stdin (and
    // the non-ASCII paths in requests) with the ANSI code page.
    arguments.insert (arguments.end(), { "-X", "utf8" });
#endif
    arguments.push_back (fixture ("stub_worker.py").getFullPathName().toStdString());
    return WorkerLaunch { *python, std::move (arguments), std::nullopt, std::nullopt };
}

struct Collected
{
    std::vector<SeparationUpdate> updates;
    std::optional<WorkerClientError> error;
};

Collected collect (SeparationJob& job)
{
    Collected result;
    try
    {
        while (auto update = job.next())
            result.updates.push_back (*update);
    }
    catch (const WorkerClientError& error)
    {
        result.error = error;
    }
    return result;
}

struct TempDir
{
    juce::File dir = juce::File::createTempFile ("gc-tests");
    TempDir() { dir.createDirectory(); }
    ~TempDir() { dir.deleteRecursively(); }
};

template <typename Function>
std::optional<WorkerClientError> errorOf (Function&& function)
{
    try
    {
        function();
    }
    catch (const WorkerClientError& error)
    {
        return error;
    }
    return std::nullopt;
}
} // namespace

TEST_CASE ("WorkerClient: hello returns the worker info", "[worker][client]")
{
    WorkerClient client (stubLaunch());
    WorkerInfo expected;
    expected.protocolVersion = 1;
    expected.device = "gpu:0";
    expected.separatorVersion = "stub";
    expected.supportsTranscription = true;
    CHECK (client.hello() == expected);
    CHECK (client.isRunning());
    client.shutdown();
    CHECK_FALSE (client.isRunning());
}

TEST_CASE ("WorkerClient: lists models", "[worker][client]")
{
    WorkerClient client (stubLaunch());
    const auto models = client.listModels();
    REQUIRE (models.size() == 1);
    CHECK (models[0].id == "ok");
    client.shutdown();
}

TEST_CASE ("WorkerClient: a separation streams stages, progress and the result", "[worker][client]")
{
    TempDir temp;
    WorkerClient client (stubLaunch());
    const auto input = temp.dir.getChildFile ("weird name; rm -rf ~ $(x) \"q\" Κύμα.wav");
    const auto job = client.separate (input, temp.dir.getChildFile ("out"), "ok");
    const auto [updates, error] = collect (*job);
    CHECK_FALSE (error.has_value());
    REQUIRE_FALSE (updates.empty());
    CHECK (updates.front() == SeparationUpdate { StageUpdate { SeparationStage::loadingModel } });
    CHECK (std::find (updates.begin(), updates.end(), SeparationUpdate { ProgressUpdate { 1.0, SeparationStage::separating } }) != updates.end());
    const auto* finished = std::get_if<FinishedUpdate> (&updates.back());
    REQUIRE (finished != nullptr);
    CHECK (finished->stems.at (StemKind::vocals) == temp.dir.getChildFile ("out").getChildFile ("vocals.wav"));
    CHECK (finished->elapsed == 0.5);
    client.shutdown();
}

TEST_CASE ("WorkerClient: cancelling a job ends it with cancelled", "[worker][client]")
{
    TempDir temp;
    WorkerClient client (stubLaunch());
    const auto job = client.separate (temp.dir.getChildFile ("a.wav"), temp.dir.getChildFile ("o"), "slow");
    bool gotProgress = false;
    std::optional<WorkerClientError> error;
    try
    {
        while (const auto update = job->next())
            if (std::holds_alternative<ProgressUpdate> (*update) && ! gotProgress)
            {
                gotProgress = true;
                client.cancel (job->id());
            }
        FAIL ("the job finished without cancellation");
    }
    catch (const WorkerClientError& failure)
    {
        error = failure;
    }
    CHECK (error == WorkerClientError::cancelled());
    CHECK (gotProgress);
    client.shutdown();
}

TEST_CASE ("WorkerClient: a worker error is surfaced", "[worker][client]")
{
    TempDir temp;
    WorkerClient client (stubLaunch());
    const auto job = client.separate (temp.dir.getChildFile ("a.wav"), temp.dir.getChildFile ("o"), "fail");
    const auto [updates, error] = collect (*job);
    CHECK (error == WorkerClientError::worker ("separation_failed", "boom"));
    client.shutdown();
}

TEST_CASE ("WorkerClient: a crashed worker fails the job and is relaunched on the next request", "[worker][client]")
{
    TempDir temp;
    WorkerClient client (stubLaunch());
    const auto job = client.separate (temp.dir.getChildFile ("a.wav"), temp.dir.getChildFile ("o"), "crash");
    const auto [updates, error] = collect (*job);
    CHECK (error == WorkerClientError::workerExited (3));
    CHECK (client.hello().device == "gpu:0");
    client.shutdown();
}

TEST_CASE ("WorkerClient: a launch failure is reported", "[worker][client]")
{
    const auto missing = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("gc-nonexistent/python");
    WorkerClient client (WorkerLaunch { missing, {}, std::nullopt, std::nullopt });
    const auto error = errorOf ([&] { client.hello(); });
    REQUIRE (error.has_value());
    CHECK (error->kind() == WorkerClientError::Kind::launchFailed);

    TempDir temp;
    const auto job = client.separate (temp.dir.getChildFile ("a.wav"), temp.dir.getChildFile ("o"), "ok");
    const auto [updates, jobError] = collect (*job);
    CHECK (updates.empty());
    REQUIRE (jobError.has_value());
    CHECK (jobError->kind() == WorkerClientError::Kind::launchFailed);
    CHECK_FALSE (client.isRunning());
}

TEST_CASE ("WorkerClient: concurrent requests are routed by id", "[worker][client]")
{
    WorkerClient client (stubLaunch());
    std::vector<std::future<std::string>> answers;
    for (int i = 0; i < 8; ++i)
        answers.push_back (std::async (std::launch::async, [&client, i]
                                       { return i % 2 == 0 ? client.hello().device : client.listModels().at (0).id; }));
    for (int i = 0; i < 8; ++i)
        CHECK (answers[static_cast<std::size_t> (i)].get() == (i % 2 == 0 ? "gpu:0" : "ok"));
    client.shutdown();
}

TEST_CASE ("WorkerClient: reads transcribed words with Unicode and spaces", "[worker][client]")
{
    WorkerClient client (stubLaunch());
    const auto input = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("vocals ; $.wav");
    CHECK (client.transcribe (input, "el") == std::vector<TranscribedWord> { { "Κύμα", 2.5, 3.0 } });
    client.shutdown();
}

TEST_CASE ("WorkerClient: a transcription error from the worker is surfaced", "[worker][client]")
{
    WorkerClient client (stubLaunch());
    const auto input = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("other.wav");
    CHECK (errorOf ([&] { client.transcribe (input, "el"); }) == WorkerClientError::worker ("invalid_input", "unexpected request"));
    client.shutdown();
}

TEST_CASE ("WorkerClient: an unsupported language is refused before the worker starts", "[worker][client]")
{
    WorkerClient client (stubLaunch());
    const auto input = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("vocals ; $.wav");
    CHECK (errorOf ([&] { client.transcribe (input, "tlh"); }) == WorkerClientError::transcriptionUnavailable());
    CHECK_FALSE (client.isRunning());
}

TEST_CASE ("WorkerClient: a cancelled transcription does not leave a waiting caller", "[worker][client]")
{
    WorkerClient client (stubLaunch());
    gc::process::CancelToken token;
    auto task = std::async (std::launch::async, [&]
                            { return errorOf ([&] { client.transcribe (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("slow.wav"), "auto", token); }); });
    std::this_thread::sleep_for (std::chrono::milliseconds (150));
    token.cancel();
    REQUIRE (task.wait_for (std::chrono::seconds (10)) == std::future_status::ready);
    CHECK (task.get() == WorkerClientError::cancelled());
    // The worker is still usable afterwards.
    CHECK (client.hello().device == "gpu:0");
    client.shutdown();
}

TEST_CASE ("WorkerClient: a transcription cancelled up front never reaches the worker", "[worker][client]")
{
    WorkerClient client (stubLaunch());
    gc::process::CancelToken token;
    token.cancel();
    CHECK (errorOf ([&] { client.transcribe (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("vocals ; $.wav"), "el", token); })
           == WorkerClientError::cancelled());
    client.shutdown();
}

TEST_CASE ("WorkerClient: shutting down fails the requests in flight", "[worker][client]")
{
    TempDir temp;
    WorkerClient client (stubLaunch());
    const auto job = client.separate (temp.dir.getChildFile ("a.wav"), temp.dir.getChildFile ("o"), "slow");
    REQUIRE (job->next().has_value()); // the worker is running the job
    client.shutdown();
    const auto [updates, error] = collect (*job);
    REQUIRE (error.has_value());
    CHECK (error->kind() == WorkerClientError::Kind::workerExited);
    CHECK_FALSE (client.isRunning());
}

TEST_CASE ("WorkerClient: errors describe themselves like the Swift app", "[worker][client]")
{
    CHECK (std::string (WorkerClientError::launchFailed ("why").what()) == "The separation worker could not be started: why");
    CHECK (std::string (WorkerClientError::workerExited (3).what()) == "The separation worker stopped unexpectedly (status 3).");
    CHECK (std::string (WorkerClientError::worker ("c", "m").what()) == "Separation failed (c): m");
    CHECK (std::string (WorkerClientError::cancelled().what()) == "Separation was cancelled.");
    CHECK (std::string (WorkerClientError::unexpectedResponse().what()) == "The separation worker sent an unexpected response.");
    CHECK (WorkerClientError::workerExited (3).status() == 3);
    CHECK (WorkerClientError::worker ("c", "m").code() == "c");
    CHECK (WorkerClientError::worker ("c", "m").detail() == "m");
}
