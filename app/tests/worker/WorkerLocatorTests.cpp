// Port of WorkerLocatorTests.swift plus the per-OS launch rules of plan §4.6
// and §3 #17, and the backend/device flags.
#include <catch2/catch_test_macros.hpp>

#include "gc/worker/WorkerLocator.h"

#include <map>

using gc::AppPaths;
using gc::worker::WorkerBackend;
using gc::worker::WorkerDevice;
using gc::worker::WorkerLaunch;
using gc::worker::WorkerLocator;
using gc::worker::WorkerOptions;
using Platform = AppPaths::Platform;

namespace
{
// Built on first use, not during static initialisation.
const juce::File& testRoot()
{
    static const juce::File file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("gc-root");
    return file;
}
const AppPaths& testPaths()
{
    static const AppPaths value (testRoot());
    return value;
}

std::string path (const juce::File& file) { return file.getFullPathName().toStdString(); }

/** A Unix-style absolute path for the running OS (Windows has no root "/",
    and juce::File spells Windows paths with backslashes). */
std::string fakePath (const char* unixPath)
{
#if JUCE_WINDOWS
    return juce::String ("C:" + std::string (unixPath)).replaceCharacter ('/', '\\').toStdString();
#else
    return unixPath;
#endif
}

WorkerLocator::Context context (std::map<std::string, std::string> environment, std::optional<std::string> development = std::nullopt,
                                std::optional<juce::File> runtimeBase = std::nullopt, Platform platform = AppPaths::currentPlatform())
{
    WorkerLocator::Context result;
    result.platform = platform;
    result.environment = [environment] (const char* name) -> std::optional<std::string>
    {
        const auto found = environment.find (name);
        return found != environment.end() ? std::optional<std::string> (found->second) : std::nullopt;
    };
    result.developmentPython = std::move (development);
    result.runtimeBase = std::move (runtimeBase);
    return result;
}

/** A fake runtime base holding the embedded interpreter. */
struct BundledRuntime
{
    juce::File dir = juce::File::createTempFile ("gc-runtime");
    juce::File python;

    explicit BundledRuntime (Platform platform = AppPaths::currentPlatform())
    {
        python = dir.getChildFile (WorkerLocator::embeddedPythonPath (platform));
        python.getParentDirectory().createDirectory();
        python.replaceWithText ("#!/bin/sh\n");
        python.setExecutePermission (true);
    }
    ~BundledRuntime() { dir.deleteRecursively(); }
};
} // namespace

TEST_CASE ("WorkerLocator: the environment override wins", "[worker][locator]")
{
    const auto launch = WorkerLocator::launch (testPaths(), context ({ { "GC_WORKER_PYTHON", fakePath ("/env/python") }, { "HOME", "/Users/x" } }, fakePath ("/plist/python")));
    REQUIRE (launch.has_value());
    CHECK (path (launch->executable) == fakePath ("/env/python"));
}

TEST_CASE ("WorkerLocator: falls back to the development sidecar", "[worker][locator]")
{
    const auto launch = WorkerLocator::launch (testPaths(), context ({}, fakePath ("/plist/python")));
    REQUIRE (launch.has_value());
    CHECK (path (launch->executable) == fakePath ("/plist/python"));
}

TEST_CASE ("WorkerLocator: nothing when unconfigured", "[worker][locator]")
{
    CHECK (WorkerLocator::launch (testPaths(), context ({})) == std::nullopt);
    CHECK (WorkerLocator::launch (testPaths(), context ({ { "GC_WORKER_PYTHON", "" } }, std::string {})) == std::nullopt);
    // A relative interpreter would be resolved against the working directory.
    CHECK (WorkerLocator::launch (testPaths(), context ({ { "GC_WORKER_PYTHON", "python3" } })) == std::nullopt);
}

TEST_CASE ("WorkerLocator: launches the isolated module with the model directory", "[worker][locator]")
{
    const auto launch = WorkerLocator::launch (testPaths(), context ({ { "GC_WORKER_PYTHON", fakePath ("/p") } }), {});
    REQUIRE (launch.has_value());
#if JUCE_WINDOWS
    // UTF-8 mode: `-I` ignores PYTHONUTF8, and stdin must decode non-ASCII paths.
    CHECK (launch->arguments == std::vector<std::string> { "-I", "-X", "utf8", "-m", "gc_worker", "--model-dir", path (testRoot().getChildFile ("Models")) });
#else
    CHECK (launch->arguments == std::vector<std::string> { "-I", "-m", "gc_worker", "--model-dir", path (testRoot().getChildFile ("Models")) });
#endif
    CHECK (launch->stderrLog == testRoot().getChildFile ("Logs").getChildFile ("worker.log"));
}

TEST_CASE ("WorkerLocator: backend and device choices become flags", "[worker][locator]")
{
    const auto env = context ({ { "GC_WORKER_PYTHON", fakePath ("/p") } }, std::nullopt, std::nullopt, Platform::linuxOS);
    const auto models = path (testRoot().getChildFile ("Models"));
    using Args = std::vector<std::string>;
    CHECK (WorkerLocator::launch (testPaths(), env, { WorkerBackend::torch, WorkerDevice::cpu })->arguments == Args { "-I", "-m", "gc_worker", "--model-dir", models, "--backend", "torch", "--device", "cpu" });
    CHECK (WorkerLocator::launch (testPaths(), env, { WorkerBackend::automatic, WorkerDevice::cpu })->arguments == Args { "-I", "-m", "gc_worker", "--model-dir", models, "--device", "cpu" });
    CHECK (WorkerLocator::launch (testPaths(), env, { WorkerBackend::mlx, WorkerDevice::automatic })->arguments == Args { "-I", "-m", "gc_worker", "--model-dir", models, "--backend", "mlx" });
    CHECK (WorkerLocator::launch (testPaths(), env, { WorkerBackend::torch, WorkerDevice::cuda })->arguments == Args { "-I", "-m", "gc_worker", "--model-dir", models, "--backend", "torch", "--device", "cuda" });
}

TEST_CASE ("WorkerLocator: backend and device names round-trip", "[worker][locator]")
{
    for (auto backend : { WorkerBackend::automatic, WorkerBackend::mlx, WorkerBackend::torch })
        CHECK (gc::worker::parseWorkerBackend (gc::worker::toString (backend)) == backend);
    for (auto device : { WorkerDevice::automatic, WorkerDevice::cpu, WorkerDevice::cuda })
        CHECK (gc::worker::parseWorkerDevice (gc::worker::toString (device)) == device);
    CHECK (gc::worker::toString (WorkerBackend::automatic) == "auto");
    CHECK (gc::worker::toString (WorkerDevice::automatic) == "auto");
    CHECK (gc::worker::parseWorkerBackend ("gpu") == std::nullopt);
    CHECK (gc::worker::parseWorkerDevice ("mps") == std::nullopt);
    CHECK (WorkerOptions {}.arguments().empty());
}

TEST_CASE ("WorkerLocator: the environment is minimal and private", "[worker][locator]")
{
    const auto launch = WorkerLocator::launch (testPaths(), context ({ { "GC_WORKER_PYTHON", fakePath ("/p") }, { "HOME", "/Users/x" }, { "SECRET_TOKEN", "s" } }, std::nullopt, std::nullopt, Platform::macOS));
    REQUIRE (launch.has_value());
    REQUIRE (launch->environment.has_value());
    const auto& env = *launch->environment;
    CHECK (env.count ("SECRET_TOKEN") == 0);
    // Libraries in the worker write caches under $HOME; keep them inside the app's folder.
    CHECK (env.at ("HOME") == path (testRoot().getChildFile ("WorkerHome")));
    CHECK (env.at ("HF_HUB_DISABLE_TELEMETRY") == "1");
    CHECK (env.at ("PATH").find ("/opt/homebrew/bin") != std::string::npos); // ffmpeg for the separator
    CHECK (*launch->environment == std::map<std::string, std::string> {
                                       { "PATH", "/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin" },
                                       { "HOME", path (testRoot().getChildFile ("WorkerHome")) },
                                       { "HF_HUB_DISABLE_TELEMETRY", "1" },
                                       { "DO_NOT_TRACK", "1" },
                                       { "PYTHONUNBUFFERED", "1" },
                                       { "TORCH_HOME", path (testRoot().getChildFile ("Models").getChildFile ("torch")) } });
}

TEST_CASE ("WorkerLocator: Linux uses the system PATH only", "[worker][locator]")
{
    const auto launch = WorkerLocator::launch (testPaths(), context ({ { "GC_WORKER_PYTHON", fakePath ("/p") }, { "PATH", "/home/x/bin" } }, std::nullopt, std::nullopt, Platform::linuxOS));
    REQUIRE (launch.has_value());
    CHECK (launch->environment->at ("PATH") == "/usr/local/bin:/usr/bin:/bin");
    CHECK (launch->environment->count ("USERPROFILE") == 0);
    CHECK (launch->environment->size() == 6);
}

TEST_CASE ("WorkerLocator: Windows keeps the system variables Python and CUDA need", "[worker][locator]")
{
    const auto python = fakePath ("/rt/worker/python/python.exe");
    const auto launch = WorkerLocator::launch (testPaths(), context ({ { "GC_WORKER_PYTHON", python }, { "SystemRoot", "C:\\Windows" }, { "windir", "C:\\Windows" },
                                                                 { "PATH", "C:\\evil" }, { "APPDATA", "C:\\Users\\x\\AppData\\Roaming" }, { "SECRET_TOKEN", "s" } },
                                                               std::nullopt, std::nullopt, Platform::windows));
    REQUIRE (launch.has_value());
    const auto home = path (testRoot().getChildFile ("WorkerHome"));
    const auto pythonDir = path (juce::File (python).getParentDirectory());
    CHECK (*launch->environment == std::map<std::string, std::string> {
                                       { "PATH", pythonDir + ";C:\\Windows\\System32;C:\\Windows" },
                                       { "HOME", home },
                                       { "USERPROFILE", home },
                                       { "APPDATA", home },
                                       { "LOCALAPPDATA", home },
                                       { "SYSTEMROOT", "C:\\Windows" },
                                       { "WINDIR", "C:\\Windows" },
                                       { "HF_HUB_DISABLE_TELEMETRY", "1" },
                                       { "DO_NOT_TRACK", "1" },
                                       { "PYTHONUNBUFFERED", "1" },
                                       { "TORCH_HOME", path (testRoot().getChildFile ("Models").getChildFile ("torch")) } });
    CHECK (launch->arguments.front() == "-I");
    CHECK (launch->arguments[1] == "-X");
    CHECK (launch->arguments[2] == "utf8");
}

TEST_CASE ("WorkerLocator: Windows without SystemRoot falls back to C:\\Windows", "[worker][locator]")
{
    const auto launch = WorkerLocator::launch (testPaths(), context ({ { "GC_WORKER_PYTHON", fakePath ("/p") } }, std::nullopt, std::nullopt, Platform::windows));
    REQUIRE (launch.has_value());
    CHECK (launch->environment->at ("SYSTEMROOT") == "C:\\Windows");
    CHECK (launch->environment->at ("WINDIR") == "C:\\Windows");
}

TEST_CASE ("WorkerLocator: embedded runtime paths per OS", "[worker][locator]")
{
    CHECK (WorkerLocator::embeddedPythonPath (Platform::macOS) == "worker/python/bin/python3");
    CHECK (WorkerLocator::embeddedPythonPath (Platform::linuxOS) == "worker/python/bin/python3");
    CHECK (WorkerLocator::embeddedPythonPath (Platform::windows) == "worker/python/python.exe");
}

TEST_CASE ("WorkerLocator: prefers the embedded runtime over the development path", "[worker][locator]")
{
    const BundledRuntime runtime;
    const auto launch = WorkerLocator::launch (testPaths(), context ({}, fakePath ("/plist/python"), runtime.dir));
    REQUIRE (launch.has_value());
    CHECK (launch->executable == runtime.python);
    REQUIRE (launch->arguments.size() >= 2);
    // Keep Python bytecode out of the (signed) package.
    CHECK (std::vector<std::string> (launch->arguments.begin(), launch->arguments.begin() + 2) == std::vector<std::string> { "-I", "-B" });
}

TEST_CASE ("WorkerLocator: the environment override still wins over the embedded runtime", "[worker][locator]")
{
    const BundledRuntime runtime;
    const auto launch = WorkerLocator::launch (testPaths(), context ({ { "GC_WORKER_PYTHON", fakePath ("/env/python") } }, std::nullopt, runtime.dir));
    REQUIRE (launch.has_value());
    CHECK (path (launch->executable) == fakePath ("/env/python"));
    CHECK (launch->arguments[1] != "-B");
}

TEST_CASE ("WorkerLocator: a writable copy of the embedded runtime with the same id wins", "[worker][locator]")
{
    // "Install GPU support" on a read-only package (Linux AppImage) installs
    // into <root>/WorkerRuntime/worker; the copy is only used while it was made
    // from this very runtime (runtime-id.txt from scripts/bundle-worker.py).
    const BundledRuntime runtime;
    const auto root = juce::File::createTempFile ("gc-root");
    const AppPaths paths (root);
    const auto copyBase = WorkerLocator::userRuntimeBase (paths);
    CHECK (copyBase == root.getChildFile ("WorkerRuntime"));
    const auto copyPython = copyBase.getChildFile (WorkerLocator::embeddedPythonPath (AppPaths::currentPlatform()));
    REQUIRE (copyPython.getParentDirectory().createDirectory());
    REQUIRE (copyPython.replaceWithText ("#!/bin/sh\n"));
    copyPython.setExecutePermission (true); // no execute bit on Windows
    const auto launchWith = [&] (std::optional<juce::File> base) {
        const auto launch = WorkerLocator::launch (paths, context ({}, std::nullopt, std::move (base)));
        REQUIRE (launch.has_value());
        return *launch;
    };

    // No ids, or different ids: the packaged runtime.
    CHECK (launchWith (runtime.dir).executable == runtime.python);
    REQUIRE (runtime.dir.getChildFile ("worker/runtime-id.txt").replaceWithText ("abc\n"));
    CHECK (launchWith (runtime.dir).executable == runtime.python);
    REQUIRE (copyBase.getChildFile ("worker/runtime-id.txt").replaceWithText ("old\n"));
    CHECK (launchWith (runtime.dir).executable == runtime.python);

    // The same id: the copy, also without writing bytecode.
    REQUIRE (copyBase.getChildFile ("worker/runtime-id.txt").replaceWithText ("abc\n"));
    const auto copied = launchWith (runtime.dir);
    CHECK (copied.executable == copyPython);
    CHECK (std::vector<std::string> (copied.arguments.begin(), copied.arguments.begin() + 2) == std::vector<std::string> { "-I", "-B" });

    // Without a packaged runtime (development) the copy is ignored.
    CHECK (WorkerLocator::launch (paths, context ({}, std::nullopt, std::nullopt)) == std::nullopt);
    root.deleteRecursively();
}

TEST_CASE ("WorkerLocator: ignores a missing embedded runtime", "[worker][locator]")
{
    const auto empty = juce::File::createTempFile ("gc-runtime");
    REQUIRE (empty.createDirectory());
    const auto launch = WorkerLocator::launch (testPaths(), context ({}, fakePath ("/plist/python"), empty));
    empty.deleteRecursively();
    REQUIRE (launch.has_value());
    CHECK (path (launch->executable) == fakePath ("/plist/python"));
}

TEST_CASE ("WorkerLocator: the launch becomes a process spec with stderr in the log", "[worker][locator]")
{
    const auto launch = WorkerLocator::launch (testPaths(), context ({ { "GC_WORKER_PYTHON", fakePath ("/p") } }));
    REQUIRE (launch.has_value());
    const auto spec = launch->processSpec();
    CHECK (spec.executable == launch->executable);
    CHECK (spec.arguments == launch->arguments);
    CHECK (spec.environment == launch->environment);
    CHECK (spec.standardInput == gc::process::ProcessSpec::Input::pipe);
    CHECK (spec.standardOutput == gc::process::ProcessSpec::Output::pipe);
    CHECK (spec.standardError == gc::process::ProcessSpec::Errors::appendToFile);
    CHECK (spec.errorLog == testRoot().getChildFile ("Logs").getChildFile ("worker.log"));

    WorkerLaunch quiet { launch->executable, {}, std::nullopt, std::nullopt };
    CHECK (quiet.processSpec().standardError == gc::process::ProcessSpec::Errors::discard);
}

TEST_CASE ("WorkerLocator: the running app's context", "[worker][locator]")
{
    const auto current = WorkerLocator::currentContext();
    CHECK (current.platform == AppPaths::currentPlatform());
    REQUIRE (current.environment);
    // gc_tests is neither packaged nor has a sidecar file next to it. On
    // Windows the runtime base is always the executable's directory.
#if JUCE_WINDOWS
    CHECK (current.runtimeBase == juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory());
#else
    CHECK_FALSE (current.runtimeBase.has_value());
#endif
    CHECK_FALSE (current.developmentPython.has_value());
}
