// Integration: the C++ client launches the real Python worker (worker/gc_worker)
// through WorkerLocator (minimal environment, `-I`) with the PyTorch backend on
// the CPU, and talks hello/list_models with it.
//
// Interpreter: GC_TEST_WORKER_PYTHON, else the repository's worker/.venv (which
// scripts/test-juce.sh syncs with the torch-cpu extra before running gc_tests).
// Skipped when neither exists (e.g. the C++-only CI jobs with SKIP_PYTHON=1).
// Run alone with: gc_tests "[integration]"
#include <catch2/catch_test_macros.hpp>

#include "gc/domain/ModelSelection.h"
#include "gc/worker/WorkerClient.h"
#include "gc/worker/WorkerLocator.h"

#include <algorithm>
#include <set>

using namespace gc::worker;

namespace
{
std::optional<juce::File> workerPython()
{
    const auto override = juce::SystemStats::getEnvironmentVariable ("GC_TEST_WORKER_PYTHON", {});
    if (override.isNotEmpty())
        return juce::File (override).existsAsFile() ? std::optional<juce::File> (juce::File (override)) : std::nullopt;
    const auto venv = juce::File (GC_TEST_FIXTURES_DIR).getParentDirectory().getParentDirectory().getParentDirectory().getChildFile ("worker/.venv");
#if JUCE_WINDOWS
    const auto python = venv.getChildFile ("Scripts/python.exe");
#else
    const auto python = venv.getChildFile ("bin/python");
#endif
    return python.existsAsFile() ? std::optional<juce::File> (python) : std::nullopt;
}

struct TempRoot
{
    juce::File dir = juce::File::createTempFile ("gc-worker-root");
    gc::AppPaths paths { dir };
    TempRoot() { paths.createDirectories(); }
    ~TempRoot() { dir.deleteRecursively(); }
};
} // namespace

TEST_CASE ("Worker integration: hello and list_models with the PyTorch backend on the CPU", "[worker][integration][python]")
{
    const auto python = workerPython();
    if (! python)
        SKIP ("No worker virtualenv (run scripts/test-juce.sh, or set GC_TEST_WORKER_PYTHON)");

    TempRoot root;
    auto context = WorkerLocator::currentContext();
    context.runtimeBase.reset();
    context.developmentPython.reset();
    const auto pythonPath = python->getFullPathName().toStdString();
    context.environment = [pythonPath] (const char* name) -> std::optional<std::string>
    {
        if (std::string_view (name) == "GC_WORKER_PYTHON")
            return pythonPath;
        const auto value = juce::SystemStats::getEnvironmentVariable (name, {});
        return value.isEmpty() ? std::nullopt : std::optional<std::string> (value.toStdString());
    };
    const auto launch = WorkerLocator::launch (root.paths, context, { WorkerBackend::torch, WorkerDevice::cpu });
    REQUIRE (launch.has_value());

    WorkerClient client (*launch);
    const auto info = client.hello();
    INFO ("startup_error: " << info.startupError.value_or ("none") << "; see " << root.paths.logs().getChildFile ("worker.log").getFullPathName());
    CHECK (info.protocolVersion == 1);
    CHECK (info.backend == "torch");
    CHECK (info.device == "cpu");
    CHECK (std::find (info.devices.begin(), info.devices.end(), "cpu") != info.devices.end());
    CHECK_FALSE (info.startupError.has_value());
    CHECK (info.separatorVersion.has_value());

    const auto models = client.listModels();
    std::set<std::string> ids;
    for (const auto& model : models)
    {
        ids.insert (model.id);
        CHECK (model.isAvailable);
        CHECK_FALSE (model.requiresConversion); // only MLX entries convert
        CHECK_FALSE (model.isInstalled);        // fresh model folder
    }
    CHECK (ids == std::set<std::string> { "bs-roformer-sw-vocals", "bs-roformer-sw", "htdemucs", "htdemucs-ft", "studio-vocals", "studio-band4" });

    // The catalog offers every mode, so the UI can offer every practice goal on the CPU.
    const gc::ModelSelection selection (models);
    CHECK (selection.availableModes() == std::vector<gc::SeparationMode> { gc::SeparationMode::vocals, gc::SeparationMode::band4, gc::SeparationMode::band6 });
    CHECK (gc::availableGoals (selection).size() == gc::allPracticeGoals.size());

    client.shutdown();
    CHECK_FALSE (client.isRunning());
    // The worker's stderr went to the log inside the data root.
    CHECK (root.paths.logs().getChildFile ("worker.log").existsAsFile());
}
