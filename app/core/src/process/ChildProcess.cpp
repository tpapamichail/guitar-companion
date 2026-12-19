#include "gc/process/ChildProcess.h"

#include <reproc++/reproc.hpp>

#include <algorithm>
#include <array>
#include <cstdio>
#include <tuple>
#include <mutex>

#if ! JUCE_WINDOWS
    #include <csignal>
    #include <sys/resource.h>
#endif

namespace gc::process
{
namespace
{
void ignoreSigpipeOnce()
{
#if ! JUCE_WINDOWS
    static std::once_flag once;
    std::call_once (once, [] { std::signal (SIGPIPE, SIG_IGN); });
#endif
}

/** reproc's forked child closes every descriptor below the soft
    RLIMIT_NOFILE and refuses to start when that limit is above 2^20. JUCE's
    static initialiser raises the limit to RLIM_INFINITY where the hard limit
    allows (macOS), so cap the soft limit at a value that still leaves the app
    far more descriptors than it uses and keeps the child's cleanup loop short. */
void capDescriptorLimit()
{
#if ! JUCE_WINDOWS
    constexpr rlim_t cap = 65536;
    rlimit limit {};
    if (getrlimit (RLIMIT_NOFILE, &limit) == 0 && (limit.rlim_cur == RLIM_INFINITY || limit.rlim_cur > cap))
    {
        limit.rlim_cur = cap;
        setrlimit (RLIMIT_NOFILE, &limit);
    }
#endif
}

/** Opens `file` for appending; the child inherits the handle. */
std::FILE* openForAppending (const juce::File& file)
{
    if (! file.getParentDirectory().createDirectory())
        return nullptr;
#if JUCE_WINDOWS
    std::FILE* stream = _wfopen (file.getFullPathName().toWideCharPointer(), L"ab");
#else
    std::FILE* stream = std::fopen (file.getFullPathName().toRawUTF8(), "ab");
#endif
    if (stream != nullptr)
        std::fseek (stream, 0, SEEK_END); // the child writes at the inherited offset
    return stream;
}

std::string describe (const std::error_code& error) { return error.message(); }
} // namespace

struct ChildProcess::Impl
{
    reproc::process process;
    std::mutex writeMutex;
    std::mutex waitMutex;
    std::optional<int> exitStatus;
    bool inputOpen = false;
};

ChildProcess::ChildProcess (const ProcessSpec& spec) : impl (std::make_unique<Impl>())
{
    ignoreSigpipeOnce();
    capDescriptorLimit();

    if (! spec.executable.existsAsFile())
        throw ProcessError ("No such executable: " + spec.executable.getFullPathName().toStdString());

    std::vector<std::string> argv;
    argv.reserve (spec.arguments.size() + 1);
    argv.push_back (spec.executable.getFullPathName().toStdString());
    argv.insert (argv.end(), spec.arguments.begin(), spec.arguments.end());

    reproc::options options;
    if (spec.environment)
    {
        options.env.behavior = reproc::env::empty;
        options.env.extra = *spec.environment;
    }
    else
    {
        options.env.behavior = reproc::env::extend;
    }

    std::string workingDirectory;
    if (spec.workingDirectory)
    {
        workingDirectory = spec.workingDirectory->getFullPathName().toStdString();
        options.working_directory = workingDirectory.c_str();
    }

    options.redirect.in.type = spec.standardInput == ProcessSpec::Input::pipe ? reproc::redirect::pipe : reproc::redirect::discard;
    options.redirect.out.type = spec.standardOutput == ProcessSpec::Output::pipe ? reproc::redirect::pipe : reproc::redirect::discard;

    std::FILE* errorLog = nullptr;
    switch (spec.standardError)
    {
        case ProcessSpec::Errors::pipe: options.redirect.err.type = reproc::redirect::pipe; break;
        case ProcessSpec::Errors::discard: options.redirect.err.type = reproc::redirect::discard; break;
        case ProcessSpec::Errors::appendToFile:
            errorLog = openForAppending (spec.errorLog);
            if (errorLog == nullptr)
                throw ProcessError ("Cannot open the log " + spec.errorLog.getFullPathName().toStdString());
            options.redirect.err.type = reproc::redirect::file_;
            options.redirect.err.file = errorLog;
            break;
    }

    // Fallback for the destructor of reproc::process; ~ChildProcess kills first.
    options.stop = { { reproc::stop::terminate, reproc::milliseconds (1000) },
                     { reproc::stop::kill, reproc::milliseconds (2000) },
                     {} };

    const auto error = impl->process.start (argv, options);
    if (errorLog != nullptr)
        std::fclose (errorLog); // the child holds its own copy now
    if (error)
        throw ProcessError ("Cannot start " + spec.executable.getFullPathName().toStdString() + ": " + describe (error));
    impl->inputOpen = spec.standardInput == ProcessSpec::Input::pipe;
}

ChildProcess::~ChildProcess()
{
    if (! waitForExit (0))
    {
        kill();
        waitForExit (5000);
    }
}

bool ChildProcess::write (std::string_view data)
{
    const std::scoped_lock lock (impl->writeMutex);
    if (! impl->inputOpen)
        return false;
    auto* bytes = reinterpret_cast<const uint8_t*> (data.data());
    std::size_t remaining = data.size();
    while (remaining > 0)
    {
        const auto [written, error] = impl->process.write (bytes, remaining);
        if (error)
            return false;
        bytes += written;
        remaining -= written;
    }
    return true;
}

void ChildProcess::closeInput()
{
    const std::scoped_lock lock (impl->writeMutex);
    if (impl->inputOpen)
        impl->process.close (reproc::stream::in);
    impl->inputOpen = false;
}

namespace
{
std::string readStream (reproc::process& process, reproc::stream stream)
{
    std::array<uint8_t, 8192> buffer {};
    for (;;)
    {
        const auto [count, error] = process.read (stream, buffer.data(), buffer.size());
        if (error == std::errc::resource_unavailable_try_again)
            continue;
        if (error || count == 0)
            return {};
        return std::string (reinterpret_cast<const char*> (buffer.data()), count);
    }
}
} // namespace

std::string ChildProcess::readOutput() { return readStream (impl->process, reproc::stream::out); }
std::string ChildProcess::readErrors() { return readStream (impl->process, reproc::stream::err); }

std::optional<int> ChildProcess::waitForExit (int timeoutMs)
{
    // reproc_wait must not run on two threads at once, so wait in short slices
    // under the lock: other threads can still wait, kill or terminate meanwhile.
    constexpr int slice = 20;
    const auto deadline = juce::Time::getMillisecondCounter() + static_cast<juce::uint32> (std::max (0, timeoutMs));
    for (;;)
    {
        int wait = slice;
        if (timeoutMs >= 0)
            wait = std::min (slice, static_cast<int> (deadline - std::min (deadline, juce::Time::getMillisecondCounter())));
        {
            const std::scoped_lock lock (impl->waitMutex);
            if (impl->exitStatus)
                return impl->exitStatus;
            const auto [status, error] = impl->process.wait (reproc::milliseconds (wait));
            if (! error)
            {
                impl->exitStatus = status;
                return status;
            }
            if (error != std::errc::timed_out)
                return std::nullopt;
        }
        if (timeoutMs >= 0 && wait < slice)
            return std::nullopt;
        if (timeoutMs >= 0 && juce::Time::getMillisecondCounter() >= deadline)
            return std::nullopt;
    }
}

void ChildProcess::terminate()
{
    const std::scoped_lock lock (impl->waitMutex);
    if (! impl->exitStatus)
        impl->process.terminate();
}

void ChildProcess::kill()
{
    const std::scoped_lock lock (impl->waitMutex);
    if (! impl->exitStatus)
        impl->process.kill();
}

int ChildProcess::processID() const
{
    const auto [pid, error] = impl->process.pid();
    return error ? 0 : pid;
}

ProcessResult run (ProcessSpec spec, std::string_view input, const CancelToken* cancel)
{
    if (spec.standardInput == ProcessSpec::Input::pipe && input.empty())
        spec.standardInput = ProcessSpec::Input::none;

    ChildProcess child (spec);
    auto& process = child.impl->process;

    if (spec.standardInput == ProcessSpec::Input::pipe)
    {
        // Small inputs fit the pipe buffer; larger ones would need a writer thread.
        child.write (input);
        child.closeInput();
    }

    ProcessResult result;
    int interests = 0;
    if (spec.standardOutput == ProcessSpec::Output::pipe)
        interests |= reproc::event::out;
    if (spec.standardError == ProcessSpec::Errors::pipe)
        interests |= reproc::event::err;

    std::array<uint8_t, 8192> buffer {};
    while (interests != 0)
    {
        if (cancel != nullptr && cancel->isCancelled())
            break;
        const auto [events, error] = process.poll (interests, reproc::milliseconds (50));
        if (error == std::errc::broken_pipe)
            break; // every pipe is closed
        if (error && error != std::errc::timed_out)
            break;
        for (const auto [event, stream, target] : { std::tuple { reproc::event::out, reproc::stream::out, &result.output },
                                                    std::tuple { reproc::event::err, reproc::stream::err, &result.errors } })
        {
            if ((events & event) == 0)
                continue;
            const auto [count, readError] = process.read (stream, buffer.data(), buffer.size());
            if (readError == std::errc::broken_pipe || (! readError && count == 0))
                interests &= ~event; // end-of-file on this stream
            else if (! readError)
                target->append (reinterpret_cast<const char*> (buffer.data()), count);
        }
    }

    if (cancel != nullptr)
    {
        while (! cancel->isCancelled())
            if (const auto status = child.waitForExit (50))
            {
                result.exitStatus = *status;
                return result;
            }
        child.terminate();
        if (! child.waitForExit (2000))
            child.kill();
        result.exitStatus = child.waitForExit().value_or (-1);
        result.cancelled = true;
        return result;
    }
    result.exitStatus = child.waitForExit().value_or (-1);
    return result;
}
} // namespace gc::process
