#include "gc/app/GpuSupport.h"

#include "gc/process/ToolLocator.h"

#include <algorithm>

namespace gc::app
{
namespace
{
using Platform = AppPaths::Platform;

std::string pathOf (const juce::File& file) { return file.getFullPathName().toStdString(); }

/** uv's last non-empty error line (its summary of what went wrong). */
std::string lastLine (const std::string& text)
{
    auto lines = juce::StringArray::fromLines (juce::String::fromUTF8 (text.c_str()));
    lines.removeEmptyStrings (true);
    return lines.isEmpty() ? std::string() : lines[lines.size() - 1].trim().toStdString();
}

juce::File systemRoot()
{
#if JUCE_WINDOWS
    return juce::File (juce::File::getSpecialLocation (juce::File::windowsSystemDirectory).getFullPathName().substring (0, 3));
#else
    return juce::File ("/");
#endif
}
} // namespace

std::optional<process::ProcessSpec> GpuSupport::installCommand (const worker::WorkerLocator::Context& context, Variant variant)
{
    if (context.platform == Platform::macOS || ! context.runtimeBase)
        return std::nullopt;
    const auto& base = *context.runtimeBase;
    const auto windows = context.platform == Platform::windows;
    const auto python = base.getChildFile (worker::WorkerLocator::embeddedPythonPath (context.platform));
    const auto uv = base.getChildFile (windows ? "worker/uv.exe" : "worker/uv");
    const auto requirements = base.getChildFile (variant == Variant::cuda ? "worker/torch-cuda.txt" : "worker/torch-cpu.txt");
    if (! process::ToolLocator::isExecutableFile (python) || ! process::ToolLocator::isExecutableFile (uv)
        || ! requirements.existsAsFile())
        return std::nullopt;

    process::ProcessSpec spec;
    spec.executable = uv;
    spec.arguments = { "pip",
                       "install",
                       "--python",
                       pathOf (python),
                       "--require-hashes",
                       "--extra-index-url",
                       variant == Variant::cuda ? "https://download.pytorch.org/whl/cu132" : "https://download.pytorch.org/whl/cpu",
                       "--index-strategy",
                       "unsafe-best-match",
                       "-r",
                       pathOf (requirements) };
    // The inherited environment keeps the user's proxy settings for the download.
    spec.standardInput = process::ProcessSpec::Input::none;
    spec.standardOutput = process::ProcessSpec::Output::discard;
    spec.standardError = process::ProcessSpec::Errors::pipe;
    return spec;
}

bool GpuSupport::nvidiaDriverPresent (Platform platform, const juce::File& root)
{
    switch (platform)
    {
        case Platform::linuxOS: return root.getChildFile ("proc/driver/nvidia/version").exists();
        case Platform::windows: return root.getChildFile ("Windows/System32/nvcuda.dll").existsAsFile();
        case Platform::macOS: return false;
    }
    return false;
}

GpuSupport::GpuSupport (AppController& controller, Executor& backgroundExecutor, Options gpuOptions)
    : app (controller), executor (backgroundExecutor), options (std::move (gpuOptions))
{
    if (! options.nvidiaDriver)
        options.nvidiaDriver = [platform = options.context.platform] { return nvidiaDriverPresent (platform, systemRoot()); };
    if (! options.runner)
        options.runner = [] (const process::ProcessSpec& spec, const process::CancelToken& cancel) {
            return process::run (spec, {}, &cancel);
        };
    app.addListener (this);
}

GpuSupport::~GpuSupport()
{
    app.removeListener (this);
    *alive = false;
    if (token)
        token->cancel();
}

GpuSupport::Availability GpuSupport::availability() const
{
    const auto& devices = app.workerStatus().info.devices;
    if (std::any_of (devices.begin(), devices.end(), [] (const std::string& d) { return d.rfind ("cuda", 0) == 0; }))
        return Availability::installed;
    if (! installCommand (options.context, Variant::cuda))
        return Availability::notOffered;
    return options.nvidiaDriver() ? Availability::offered : Availability::needsNvidiaDriver;
}

void GpuSupport::install()
{
    if (currentState == State::installing)
        return;
    const auto spec = installCommand (options.context, Variant::cuda);
    if (! spec)
        return;
    failure.clear();
    token = process::CancelToken();
    setState (State::installing);
    executor.background ([this, &poster = executor, command = *spec, cancel = *token, runner = options.runner, keepAlive = alive] {
        process::ProcessResult result;
        std::string error;
        try
        {
            result = runner (command, cancel);
        }
        catch (const std::exception& e)
        {
            error = e.what();
            result.exitStatus = -1;
        }
        // `this` may be gone by now: only the executor (it outlives us) is used here.
        poster.post ([this, result, error, keepAlive] {
            if (! *keepAlive)
                return;
            token.reset();
            if (result.cancelled)
            {
                setState (State::cancelled);
                return;
            }
            if (result.exitStatus != 0)
            {
                failure = error.empty() ? lastLine (result.errors) : error;
                if (failure.empty())
                    failure = "uv exited with status " + std::to_string (result.exitStatus);
                setState (State::failed);
                return;
            }
            setState (State::succeeded);
            app.setWorkerOptions (app.workerOptions()); // restarts the worker on the new torch build
        });
    });
}

void GpuSupport::cancel()
{
    if (token)
        token->cancel();
}

void GpuSupport::appControllerChanged()
{
    // The worker's devices decide `installed`; let the view refresh.
}

void GpuSupport::setState (State state)
{
    currentState = state;
    if (onChange)
        onChange();
}
} // namespace gc::app
