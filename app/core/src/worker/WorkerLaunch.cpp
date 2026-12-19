#include "gc/worker/WorkerLaunch.h"

namespace gc::worker
{
std::string_view toString (WorkerBackend backend)
{
    switch (backend)
    {
        case WorkerBackend::automatic: return "auto";
        case WorkerBackend::mlx: return "mlx";
        case WorkerBackend::torch: return "torch";
    }
    return "auto";
}

std::string_view toString (WorkerDevice device)
{
    switch (device)
    {
        case WorkerDevice::automatic: return "auto";
        case WorkerDevice::cpu: return "cpu";
        case WorkerDevice::cuda: return "cuda";
    }
    return "auto";
}

std::optional<WorkerBackend> parseWorkerBackend (std::string_view text)
{
    for (auto backend : { WorkerBackend::automatic, WorkerBackend::mlx, WorkerBackend::torch })
        if (toString (backend) == text)
            return backend;
    return std::nullopt;
}

std::optional<WorkerDevice> parseWorkerDevice (std::string_view text)
{
    for (auto device : { WorkerDevice::automatic, WorkerDevice::cpu, WorkerDevice::cuda })
        if (toString (device) == text)
            return device;
    return std::nullopt;
}

std::vector<std::string> WorkerOptions::arguments() const
{
    std::vector<std::string> result;
    if (backend != WorkerBackend::automatic)
        result.insert (result.end(), { "--backend", std::string (toString (backend)) });
    if (device != WorkerDevice::automatic)
        result.insert (result.end(), { "--device", std::string (toString (device)) });
    return result;
}

process::ProcessSpec WorkerLaunch::processSpec() const
{
    process::ProcessSpec spec;
    spec.executable = executable;
    spec.arguments = arguments;
    spec.environment = environment;
    spec.standardInput = process::ProcessSpec::Input::pipe;
    spec.standardOutput = process::ProcessSpec::Output::pipe;
    if (stderrLog)
    {
        spec.standardError = process::ProcessSpec::Errors::appendToFile;
        spec.errorLog = *stderrLog;
    }
    else
    {
        spec.standardError = process::ProcessSpec::Errors::discard;
    }
    return spec;
}
} // namespace gc::worker
