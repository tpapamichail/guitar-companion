#pragma once

#include "gc/library/AppPaths.h"
#include "gc/worker/WorkerLaunch.h"

#include <functional>
#include <optional>
#include <string>

namespace gc::worker
{
/** Resolves how to launch the Python worker (plan §4.6, §3 #17).

    Order: the `GC_WORKER_PYTHON` environment variable (development override),
    then the self-contained runtime shipped with the app, then the development
    sidecar file `worker-python.txt` next to the executable (the equivalent of
    the Swift `GCWorkerPython` Info.plist key; release builds have none).

    The worker gets a minimal environment: no inherited secrets, telemetry
    disabled, `HOME` (and on Windows `USERPROFILE`, `APPDATA`, `LOCALAPPDATA`)
    inside the app's folder, a fixed `PATH`. */
class WorkerLocator
{
public:
    struct Context
    {
        AppPaths::Platform platform = AppPaths::currentPlatform();
        std::function<std::optional<std::string> (const char*)> environment;
        /** Where the embedded runtime lives: macOS `<App>.app/Contents/Resources`,
            Windows the install directory, Linux `$APPDIR/usr/lib/guitar-companion`.
            `nullopt` when the app is not packaged. */
        std::optional<juce::File> runtimeBase;
        /** The development interpreter from `worker-python.txt`, if any. */
        std::optional<std::string> developmentPython;
    };

    /** `worker/python/bin/python3`, or `worker/python/python.exe` on Windows. */
    static std::string embeddedPythonPath (AppPaths::Platform platform);

    /** `<root>/WorkerRuntime`: a writable copy of the packaged runtime's
        `worker/` folder, made by "Install GPU support" when the package is
        read-only (Linux AppImage). Used instead of the packaged runtime while
        both `worker/runtime-id.txt` files match. */
    static juce::File userRuntimeBase (const AppPaths& paths);

    /** `<base>/worker/runtime-id.txt` (trimmed); empty when absent. */
    static juce::String runtimeID (const juce::File& base);

    /** `nullopt` when no interpreter is configured. */
    static std::optional<WorkerLaunch> launch (const AppPaths& paths, const Context& context, const WorkerOptions& options = {});

    /** The context of the running app (real environment, executable location,
        sidecar file). */
    static Context currentContext();
};
} // namespace gc::worker
