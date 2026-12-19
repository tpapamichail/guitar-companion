#include "gc/worker/WorkerLocator.h"

#include "gc/process/ToolLocator.h"

namespace gc::worker
{
namespace
{
using Platform = AppPaths::Platform;

std::string pathOf (const juce::File& file) { return file.getFullPathName().toStdString(); }

std::optional<juce::File> absoluteFile (const std::optional<std::string>& path)
{
    if (! path || path->empty())
        return std::nullopt;
    const juce::String text (juce::CharPointer_UTF8 (path->c_str()));
    if (! juce::File::isAbsolutePath (text))
        return std::nullopt;
    return juce::File (text);
}

std::map<std::string, std::string> environmentFor (const AppPaths& paths, const WorkerLocator::Context& context, const juce::File& python)
{
    const auto home = pathOf (paths.workerHome());
    std::map<std::string, std::string> env {
        { "HOME", home },
        { "HF_HUB_DISABLE_TELEMETRY", "1" },
        { "DO_NOT_TRACK", "1" },
        { "PYTHONUNBUFFERED", "1" },
        { "TORCH_HOME", pathOf (paths.models().getChildFile ("torch")) },
    };
    switch (context.platform)
    {
        case Platform::macOS:
            // Homebrew first so the separator finds ffmpeg.
            env["PATH"] = "/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin";
            break;
        case Platform::linuxOS:
            env["PATH"] = "/usr/local/bin:/usr/bin:/bin";
            break;
        case Platform::windows:
        {
            auto systemRoot = context.environment ? context.environment ("SystemRoot") : std::nullopt;
            if (! systemRoot && context.environment)
                systemRoot = context.environment ("SYSTEMROOT");
            const auto root = systemRoot.value_or ("C:\\Windows");
            // Python and the CUDA DLLs need SYSTEMROOT/WINDIR; caches stay in WorkerHome.
            env["PATH"] = pathOf (python.getParentDirectory()) + ";" + root + "\\System32;" + root;
            env["SYSTEMROOT"] = root;
            env["WINDIR"] = root;
            env["USERPROFILE"] = home;
            env["APPDATA"] = home;
            env["LOCALAPPDATA"] = home;
            break;
        }
    }
    return env;
}
} // namespace

std::string WorkerLocator::embeddedPythonPath (Platform platform)
{
    return platform == Platform::windows ? "worker/python/python.exe" : "worker/python/bin/python3";
}

juce::File WorkerLocator::userRuntimeBase (const AppPaths& paths) { return paths.root().getChildFile ("WorkerRuntime"); }

juce::String WorkerLocator::runtimeID (const juce::File& base)
{
    // Written by scripts/bundle-worker.py.
    return base.getChildFile ("worker/runtime-id.txt").loadFileAsString().trim();
}

std::optional<WorkerLaunch> WorkerLocator::launch (const AppPaths& paths, const Context& context, const WorkerOptions& options)
{
    std::optional<juce::File> embedded;
    if (context.runtimeBase)
        if (const auto candidate = context.runtimeBase->getChildFile (embeddedPythonPath (context.platform)); process::ToolLocator::isExecutableFile (candidate))
            embedded = candidate;

    // A writable copy made by "Install GPU support" replaces a read-only
    // package's runtime, but only while it was copied from this very runtime.
    if (embedded)
        if (const auto copy = userRuntimeBase (paths); runtimeID (*context.runtimeBase).isNotEmpty()
                                                       && runtimeID (copy) == runtimeID (*context.runtimeBase))
            if (const auto candidate = copy.getChildFile (embeddedPythonPath (context.platform)); process::ToolLocator::isExecutableFile (candidate))
                embedded = candidate;

    const auto override = context.environment ? context.environment ("GC_WORKER_PYTHON") : std::nullopt;
    std::optional<juce::File> python;
    if (override && ! override->empty())
        python = absoluteFile (override);
    else if (embedded)
        python = embedded;
    else
        python = absoluteFile (context.developmentPython);
    if (! python)
        return std::nullopt;

    // Writing .pyc files inside the (signed) package would invalidate it.
    std::vector<std::string> arguments { "-I" };
    if (python == embedded)
        arguments.push_back ("-B");
    // `-I` ignores PYTHONUTF8; without UTF-8 mode Windows decodes stdin (and
    // with it every non-ASCII path in a request) with the ANSI code page.
    if (context.platform == Platform::windows)
        arguments.insert (arguments.end(), { "-X", "utf8" });
    arguments.insert (arguments.end(), { "-m", "gc_worker", "--model-dir", pathOf (paths.models()) });
    const auto flags = options.arguments();
    arguments.insert (arguments.end(), flags.begin(), flags.end());

    return WorkerLaunch { *python, std::move (arguments), environmentFor (paths, context, *python), paths.logs().getChildFile ("worker.log") };
}

WorkerLocator::Context WorkerLocator::currentContext()
{
    Context context;
    context.platform = AppPaths::currentPlatform();
    context.environment = [] (const char* name) -> std::optional<std::string>
    {
        const auto value = juce::SystemStats::getEnvironmentVariable (name, {});
        return value.isEmpty() ? std::nullopt : std::optional<std::string> (value.toStdString());
    };

    const auto executable = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
    switch (context.platform)
    {
        case Platform::macOS:
        {
            // <App>.app/Contents/MacOS/<exe> → <App>.app/Contents/Resources
            const auto macOS = executable.getParentDirectory();
            if (macOS.getFileName() == "MacOS" && macOS.getParentDirectory().getFileName() == "Contents")
                context.runtimeBase = macOS.getParentDirectory().getChildFile ("Resources");
            break;
        }
        case Platform::windows:
            context.runtimeBase = executable.getParentDirectory();
            break;
        case Platform::linuxOS:
            if (const auto appDir = absoluteFile (context.environment ("APPDIR")))
                context.runtimeBase = appDir->getChildFile ("usr/lib/guitar-companion");
            break;
    }

    if (const auto sidecar = executable.getSiblingFile ("worker-python.txt"); sidecar.existsAsFile())
        if (const auto line = sidecar.loadFileAsString().upToFirstOccurrenceOf ("\n", false, false).trim(); line.isNotEmpty())
            context.developmentPython = line.toStdString();
    return context;
}
} // namespace gc::worker
