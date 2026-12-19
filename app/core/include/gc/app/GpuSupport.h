#pragma once

#include "gc/app/AppController.h"
#include "gc/process/CancelToken.h"
#include "gc/process/ChildProcess.h"
#include "gc/worker/WorkerLocator.h"

#include <functional>
#include <optional>
#include <string>

namespace gc::app
{
/** "Install GPU support" (plan §0.1, docs/WORKER_PROTOCOL.md): packages ship
    torch-cpu; on request the bundled `uv` installs the hash-locked CUDA
    requirements into the packaged worker runtime, then the worker restarts
    and reports `cuda:0`. Offered on Windows and Linux packages only (CUDA
    wheels exist for x64 Windows/Linux; MLX serves Apple Silicon).

    Runtime layout (WP20 packages it): `<runtime>/worker/python/…` (the
    embedded interpreter), `<runtime>/worker/uv` (`uv.exe`), and
    `<runtime>/worker/torch-cuda.txt` / `torch-cpu.txt` exported with
    `uv export --locked --no-dev --no-emit-project --extra torch-cuda|torch-cpu`.

    Message thread only (except the runner, which runs in the background). */
class GpuSupport final : private AppController::Listener
{
public:
    enum class Variant
    {
        cuda, ///< torch-cuda.txt with the cu132 index
        cpu   ///< torch-cpu.txt with the cpu index (undo)
    };

    enum class Availability
    {
        notOffered,        ///< macOS, or not a packaged runtime (developers use `uv sync --extra torch-cuda`)
        needsNvidiaDriver, ///< no NVIDIA driver found: explain instead of offering
        offered,
        installed ///< the worker reports a CUDA device
    };

    enum class State
    {
        idle,
        installing,
        succeeded,
        failed,
        cancelled
    };

    using Runner = std::function<process::ProcessResult (const process::ProcessSpec&, const process::CancelToken&)>;

    struct Options
    {
        worker::WorkerLocator::Context context = worker::WorkerLocator::currentContext();
        /** Default: nvidiaDriverPresent for the context's platform and the file system root. */
        std::function<bool()> nvidiaDriver;
        /** Default: process::run. */
        Runner runner;
        /** Whether the packaged `worker/` folder can be changed in place.
            Default: juce::File::hasWriteAccess. */
        std::function<bool (const juce::File&)> isWritable;
    };

    /** The uv command (an argv array, no shell), or nullopt when the runtime
        has no interpreter, uv or requirement file, or on macOS. */
    static std::optional<process::ProcessSpec> installCommand (const worker::WorkerLocator::Context& context, Variant variant);

    /** Linux: `<root>/proc/driver/nvidia/version`; Windows:
        `<root>/Windows/System32/nvcuda.dll` (root = the system drive). */
    static bool nvidiaDriverPresent (AppPaths::Platform platform, const juce::File& root);

    GpuSupport (AppController& app, Executor& executor, Options options);
    ~GpuSupport() override;

    Availability availability() const;
    State state() const { return currentState; }
    /** The failure (uv's last error line) for `failed`. */
    const std::string& message() const { return failure; }

    /** Starts the CUDA install (ignored while one runs or when not offered). */
    void install();
    void cancel();

    /** Called on every state change (message thread). */
    std::function<void()> onChange;

private:
    void appControllerChanged() override;
    void setState (State state);

    AppController& app;
    Executor& executor;
    Options options;
    State currentState = State::idle;
    std::string failure;
    std::optional<process::CancelToken> token;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};
} // namespace gc::app
