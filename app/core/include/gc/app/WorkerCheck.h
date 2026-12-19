#pragma once

#include "gc/app/AppController.h"

#include <optional>
#include <string>

namespace gc::app
{
/** `--gc-worker-check [<report-file>]`: the packaged app's headless smoke test
    (WP20). The app starts without windows, waits for the worker's `hello`
    through the runtime WorkerLocator finds, writes one line to stdout and the
    report file, and exits with 0 (ready) or 1 (unavailable, a backend startup
    error, or no answer before the timeout). Compiled into release builds. */
struct WorkerCheck
{
    struct Request
    {
        /** Where to write the result line (Windows GUI apps have no stdout). */
        std::optional<juce::File> report;
    };

    struct Result
    {
        int exitCode = 1;
        std::string line;
    };

    /** The flag (`--gc-worker-check <file>` or `--gc-worker-check=<file>`);
        relative report paths resolve against the working directory. */
    static std::optional<Request> requested (const juce::StringArray& arguments, const juce::File& workingDirectory);

    /** `nullopt` while the worker is still connecting before the timeout. */
    static std::optional<Result> evaluate (const WorkerStatus& status, double elapsedSeconds, double timeoutSeconds);
};
} // namespace gc::app
