#pragma once

#include "gc/process/CancelToken.h"

#include <juce_core/juce_core.h>

#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace gc::process
{
/** How to start a child process. The executable gets `arguments` as its argv
    (after argv[0]) directly: no shell is involved on any OS, so user strings
    are never interpreted. On Windows reproc quotes the array into the one
    command line `CreateProcessW` needs (UTF-8 converted to UTF-16). */
struct ProcessSpec
{
    enum class Input
    {
        pipe, ///< write with `ChildProcess::write`, end with `closeInput`
        none  ///< the child reads end-of-file
    };

    enum class Output
    {
        pipe,
        discard
    };

    enum class Errors
    {
        pipe,
        discard,
        appendToFile ///< append to `errorLog` (created if missing)
    };

    juce::File executable;
    std::vector<std::string> arguments;
    /** `nullopt` inherits the parent's environment; otherwise the child gets
        exactly these variables and nothing else. */
    std::optional<std::map<std::string, std::string>> environment;
    std::optional<juce::File> workingDirectory;
    Input standardInput = Input::pipe;
    Output standardOutput = Output::pipe;
    Errors standardError = Errors::discard;
    juce::File errorLog;

    bool operator== (const ProcessSpec&) const = default;
};

class ProcessError : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

struct ProcessResult
{
    int exitStatus = 0;
    std::string output;
    std::string errors;
    bool cancelled = false;
};

/** A running child process with optional stdin/stdout/stderr pipes (reproc++).

    One thread may read stdout while others write stdin (writes are
    serialised). The destructor kills a child that is still running and reaps
    it. On POSIX, constructing the first ChildProcess ignores SIGPIPE so a dead
    child surfaces as a failed write instead of killing the app. */
class ChildProcess
{
public:
    /** Starts the process.
        @throws ProcessError when it cannot be started. */
    explicit ChildProcess (const ProcessSpec& spec);
    ~ChildProcess();

    ChildProcess (const ChildProcess&) = delete;
    ChildProcess& operator= (const ChildProcess&) = delete;

    /** Writes everything; false when the child no longer reads its input. */
    bool write (std::string_view data);
    /** Sends end-of-file to the child's stdin. */
    void closeInput();

    /** Blocks until stdout has data; an empty string means end-of-file. */
    std::string readOutput();
    /** Blocks until stderr has data (Errors::pipe); empty means end-of-file. */
    std::string readErrors();

    /** The exit status once the process has ended (128 + signal on POSIX), or
        `nullopt` when `timeoutMs` (negative = forever) passes first. */
    std::optional<int> waitForExit (int timeoutMs = -1);

    /** Asks the process to stop (SIGTERM / CTRL-BREAK). */
    void terminate();
    /** Stops the process immediately (SIGKILL / TerminateProcess). */
    void kill();

    int processID() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;

    friend ProcessResult run (ProcessSpec, std::string_view, const CancelToken*);
};

/** Runs a process to completion: writes `input` to its stdin, then closes it,
    and collects stdout and stderr (unless the spec discards them or sends
    stderr to a file). When `cancel` fires the child is terminated and the
    result is marked `cancelled`.
    @throws ProcessError when the process cannot be started. */
ProcessResult run (ProcessSpec spec, std::string_view input = {}, const CancelToken* cancel = nullptr);
} // namespace gc::process
