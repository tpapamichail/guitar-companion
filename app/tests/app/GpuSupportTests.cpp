// "Install GPU support" (plan §0.1, docs/WORKER_PROTOCOL.md): the bundled uv
// swaps torch-cpu for the CUDA build in the packaged worker runtime. The
// command is an argv array (no shell); it is offered on Windows and Linux only.
#include <catch2/catch_test_macros.hpp>

#include "AppControllerTestSupport.h"
#include "GpuTestSupport.h"
#include "gc/app/GpuSupport.h"
#include "gc/process/ToolLocator.h"

using gc::AppPaths;
using gc::app::GpuSupport;
using Platform = AppPaths::Platform;
using Runtime = gc::test::PackagedRuntime;


TEST_CASE ("GPU support: the install command runs the bundled uv on the runtime's interpreter", "[app][gpu]")
{
    Runtime linux (Platform::linuxOS);
    const auto spec = GpuSupport::installCommand (linux.context(), GpuSupport::Variant::cuda);
    REQUIRE (spec.has_value());
    CHECK (spec->executable.getFullPathName().toStdString() == linux.path ("worker/uv"));
    CHECK (spec->arguments == std::vector<std::string> { "pip", "install", "--python", linux.path ("worker/python/bin/python3"),
                                                         "--require-hashes", "--extra-index-url",
                                                         "https://download.pytorch.org/whl/cu132", "--index-strategy",
                                                         "unsafe-best-match", "-r", linux.path ("worker/torch-cuda.txt") });
    CHECK (spec->standardInput == gc::process::ProcessSpec::Input::none);

    // Undo: torch-cpu.txt with the CPU index.
    const auto undo = GpuSupport::installCommand (linux.context(), GpuSupport::Variant::cpu);
    REQUIRE (undo.has_value());
    CHECK (undo->arguments[6] == "https://download.pytorch.org/whl/cpu");
    CHECK (undo->arguments.back() == linux.path ("worker/torch-cpu.txt"));

    Runtime windows (Platform::windows);
    const auto win = GpuSupport::installCommand (windows.context(), GpuSupport::Variant::cuda);
    REQUIRE (win.has_value());
    CHECK (win->executable.getFullPathName().toStdString() == windows.path ("worker/uv.exe"));
    CHECK (win->arguments[3] == windows.path ("worker/python/python.exe"));
}

TEST_CASE ("GPU support: no command on macOS, outside a package or without uv and the requirements", "[app][gpu]")
{
    Runtime complete (Platform::linuxOS); // precondition: the same files on Linux give a command
    REQUIRE (GpuSupport::installCommand (complete.context(), GpuSupport::Variant::cuda));
    Runtime mac (Platform::macOS);
    CHECK_FALSE (GpuSupport::installCommand (mac.context(), GpuSupport::Variant::cuda));
    Runtime noUv (Platform::linuxOS, false);
    CHECK_FALSE (GpuSupport::installCommand (noUv.context(), GpuSupport::Variant::cuda));
    Runtime noRequirements (Platform::windows, true, false);
    CHECK_FALSE (GpuSupport::installCommand (noRequirements.context(), GpuSupport::Variant::cuda));
    auto development = Runtime (Platform::linuxOS).context();
    development.runtimeBase.reset();
    CHECK_FALSE (GpuSupport::installCommand (development, GpuSupport::Variant::cuda));
}

TEST_CASE ("GPU support: the NVIDIA driver is found by its files", "[app][gpu]")
{
    gc::test::TempDir dir;
    CHECK_FALSE (GpuSupport::nvidiaDriverPresent (Platform::macOS, dir.file()));
    CHECK_FALSE (GpuSupport::nvidiaDriverPresent (Platform::linuxOS, dir.file()));
    REQUIRE (dir.file().getChildFile ("proc/driver/nvidia/version").create());
    CHECK (GpuSupport::nvidiaDriverPresent (Platform::linuxOS, dir.file()));
    CHECK_FALSE (GpuSupport::nvidiaDriverPresent (Platform::windows, dir.file()));
    REQUIRE (dir.file().getChildFile ("Windows/System32/nvcuda.dll").create());
    CHECK (GpuSupport::nvidiaDriverPresent (Platform::windows, dir.file()));
}

namespace
{
struct GpuFixture : gc::test::AppFixture
{
    Runtime runtime { Platform::linuxOS };
    bool driver = true;
    bool writable = true;
    std::vector<gc::process::ProcessSpec> runs;
    std::function<gc::process::ProcessResult (const gc::process::CancelToken&)> result = [] (const gc::process::CancelToken&) {
        return gc::process::ProcessResult {};
    };

    std::unique_ptr<GpuSupport> make()
    {
        GpuSupport::Options options;
        options.context = runtime.context();
        options.nvidiaDriver = [this] { return driver; };
        options.isWritable = [this] (const juce::File&) { return writable; };
        options.runner = [this] (const gc::process::ProcessSpec& spec, const gc::process::CancelToken& cancel) {
            runs.push_back (spec);
            return result (cancel);
        };
        return std::make_unique<GpuSupport> (app(), executor, std::move (options));
    }
};
} // namespace

TEST_CASE ("GPU support: offered on Windows/Linux packages; needs the NVIDIA driver; installed once the worker reports CUDA", "[app][gpu]")
{
    GpuFixture f;
    auto gpu = f.make();
    CHECK (gpu->availability() == GpuSupport::Availability::offered);
    f.driver = false;
    CHECK (gpu->availability() == GpuSupport::Availability::needsNvidiaDriver);
    f.driver = true;

    f.worker->devices = { "cuda:0", "cpu" };
    f.app().connectWorker();
    f.executor.drain();
    CHECK (gpu->availability() == GpuSupport::Availability::installed);

    f.worker->devices = { "cpu" };
    f.app().connectWorker();
    f.executor.drain();
    f.runtime.platform = Platform::macOS;
    CHECK (f.make()->availability() == GpuSupport::Availability::notOffered);
}

TEST_CASE ("GPU support: installing runs uv in the background and restarts the worker", "[app][gpu]")
{
    GpuFixture f;
    auto gpu = f.make();
    int changes = 0;
    gpu->onChange = [&] { ++changes; };
    const auto launches = f.factoryCalls.size();

    gpu->install();
    CHECK (gpu->state() == GpuSupport::State::installing);
    CHECK (changes == 1);
    gpu->install(); // ignored while running
    f.executor.drain();
    REQUIRE (f.runs.size() == 1);
    CHECK (f.runs.front().arguments.back() == f.runtime.path ("worker/torch-cuda.txt"));
    CHECK (gpu->state() == GpuSupport::State::succeeded);
    CHECK (changes == 2);
    CHECK (f.factoryCalls.size() == launches + 1); // the worker was replaced
}

TEST_CASE ("GPU support: a failed install keeps uv's error; cancelling stops it", "[app][gpu]")
{
    GpuFixture f;
    auto gpu = f.make();
    f.result = [] (const gc::process::CancelToken&) {
        gc::process::ProcessResult r;
        r.exitStatus = 2;
        r.errors = "Resolved 80 packages\nerror: Failed to download torch: network unreachable\n";
        return r;
    };
    const auto launches = f.factoryCalls.size();
    gpu->install();
    f.executor.drain();
    CHECK (gpu->state() == GpuSupport::State::failed);
    CHECK (gpu->message() == "error: Failed to download torch: network unreachable");
    CHECK (f.factoryCalls.size() == launches); // the worker keeps running

    f.result = [] (const gc::process::CancelToken& cancel) {
        gc::process::ProcessResult r;
        r.cancelled = cancel.isCancelled();
        r.exitStatus = r.cancelled ? 143 : 0;
        return r;
    };
    gpu->install();
    gpu->cancel();
    f.executor.drain();
    CHECK (gpu->state() == GpuSupport::State::cancelled);
}

TEST_CASE ("GPU support: a read-only package installs into a writable copy of its runtime", "[app][gpu]")
{
    // The Linux AppImage is a read-only mount: the runtime is copied into
    // <root>/WorkerRuntime (WorkerLocator uses the copy while its id matches).
    GpuFixture f;
    f.writable = false;
    REQUIRE (f.runtime.dir.file().getChildFile ("worker/runtime-id.txt").replaceWithText ("abc\n"));
    REQUIRE (f.runtime.dir.file().getChildFile ("worker/python/lib/module.py").create());
    auto gpu = f.make();
    CHECK (gpu->availability() == GpuSupport::Availability::offered);
    const auto launches = f.factoryCalls.size();

    gpu->install();
    f.executor.drain();
    const auto copy = gc::worker::WorkerLocator::userRuntimeBase (f.app().paths());
    const auto copied = [&] (const char* relative) { return copy.getChildFile (relative).getFullPathName().toStdString(); };
    REQUIRE (f.runs.size() == 1);
    CHECK (f.runs.front().executable.getFullPathName().toStdString() == copied ("worker/uv"));
    CHECK (f.runs.front().arguments[3] == copied ("worker/python/bin/python3"));
    CHECK (f.runs.front().arguments.back() == copied ("worker/torch-cuda.txt"));
    CHECK (copy.getChildFile ("worker/runtime-id.txt").loadFileAsString().trim() == "abc");
    CHECK (copy.getChildFile ("worker/python/lib/module.py").existsAsFile());
#if ! JUCE_WINDOWS
    CHECK (gc::process::ToolLocator::isExecutableFile (copy.getChildFile ("worker/python/bin/python3")));
#endif
    CHECK (gpu->state() == GpuSupport::State::succeeded);
    CHECK (f.factoryCalls.size() == launches + 1);

    // A second run (e.g. the CPU undo) reuses a copy of the same runtime...
    REQUIRE (copy.getChildFile ("worker/python/lib/installed.py").create());
    gpu->install();
    f.executor.drain();
    CHECK (f.runs.size() == 2);
    CHECK (copy.getChildFile ("worker/python/lib/installed.py").exists());

    // ...and replaces a copy of an older runtime (the app was updated).
    REQUIRE (f.runtime.dir.file().getChildFile ("worker/runtime-id.txt").replaceWithText ("def\n"));
    gpu->install();
    f.executor.drain();
    CHECK (f.runs.size() == 3);
    CHECK_FALSE (copy.getChildFile ("worker/python/lib/installed.py").exists());
    CHECK (copy.getChildFile ("worker/runtime-id.txt").loadFileAsString().trim() == "def");
}

TEST_CASE ("GPU support: a failed runtime copy fails the install without running uv", "[app][gpu]")
{
    GpuFixture f;
    f.writable = false;
    // A file where the copy's folder must go.
    const auto copy = gc::worker::WorkerLocator::userRuntimeBase (f.app().paths());
    REQUIRE (copy.replaceWithText ("in the way"));
    auto gpu = f.make();
    gpu->install();
    f.executor.drain();
    CHECK (f.runs.empty());
    CHECK (gpu->state() == GpuSupport::State::failed);
    CHECK_FALSE (gpu->message().empty());
}
