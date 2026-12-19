#pragma once

#include "gc/process/ChildProcess.h"

#include <juce_core/juce_core.h>

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gc::worker
{
/** `--backend`: `auto` tries MLX on Apple Silicon, then PyTorch. */
enum class WorkerBackend
{
    automatic,
    mlx,
    torch
};

/** `--device`: `auto` lets the backend choose; `cpu` is the "use CPU" choice. */
enum class WorkerDevice
{
    automatic,
    cpu,
    cuda
};

/** Raw values as in the worker flags and settings.json (`workerBackend`,
    `workerDevice`): `auto|mlx|torch` and `auto|cpu|cuda`. */
std::string_view toString (WorkerBackend backend);
std::string_view toString (WorkerDevice device);
std::optional<WorkerBackend> parseWorkerBackend (std::string_view text);
std::optional<WorkerDevice> parseWorkerDevice (std::string_view text);

/** The user's backend/device choice. `auto` flags are not passed at all, so a
    default launch is exactly the Swift app's. */
struct WorkerOptions
{
    WorkerBackend backend = WorkerBackend::automatic;
    WorkerDevice device = WorkerDevice::automatic;

    /** `--backend X` / `--device Y` for every non-automatic choice. */
    std::vector<std::string> arguments() const;

    bool operator== (const WorkerOptions&) const = default;
};

/** How to start the worker. Arguments go to the executable directly (no
    shell), so paths and user strings are never interpreted. */
struct WorkerLaunch
{
    juce::File executable;
    std::vector<std::string> arguments;
    /** `nullopt` inherits the app's environment (tests only). */
    std::optional<std::map<std::string, std::string>> environment;
    /** stderr is appended here; discarded when absent. */
    std::optional<juce::File> stderrLog;

    /** stdin and stdout as pipes, stderr to the log. */
    process::ProcessSpec processSpec() const;

    bool operator== (const WorkerLaunch&) const = default;
};
} // namespace gc::worker
