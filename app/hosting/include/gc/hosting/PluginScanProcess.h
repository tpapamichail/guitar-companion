#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <optional>
#include <vector>

namespace gc::hosting
{
/** Out-of-process plug-in scanning: the app launches a copy of itself with

        <app> --gc-scan-plugin <format name> <file or identifier> <result file>

    (argv array, no shell). The child loads the plug-in, writes the found
    PluginDescriptions as XML to <result file> and exits 0, so a plug-in that
    crashes or hangs while loading takes down only the child. */
namespace PluginScanProcess
{
    inline constexpr const char* flag = "--gc-scan-plugin";

    /** Child side. Call at the very start of the app (before any window; WP17's
        GuitarCompanionApplication::initialise must call it with the command line
        and quit with the returned exit code).
        @returns nullopt when `arguments` is not a scan request, else the exit code
        (0 = scanned, 1 = bad request or nothing written). */
    std::optional<int> runChild (const juce::StringArray& arguments);

    struct Outcome
    {
        enum class Status
        {
            scanned,       ///< the child exited 0 (`found` may be empty)
            failed,        ///< crashed, non-zero exit or unreadable result
            timedOut,      ///< killed after the timeout
            cancelled,     ///< `shouldCancel` returned true
            couldNotStart  ///< the scanner executable could not be launched
        };

        Status status = Status::failed;
        std::vector<juce::PluginDescription> found;
        std::optional<int> exitStatus;
    };

    /** Parent side: scans one plug-in in a child process (blocking; any thread). */
    Outcome scan (const juce::File& scanner, const juce::String& formatName, const juce::String& fileOrIdentifier,
                  int timeoutMs = 60000, const std::function<bool()>& shouldCancel = {});
} // namespace PluginScanProcess

/** juce::KnownPluginList scanner that runs PluginScanProcess::scan. A plug-in whose
    scan crashes, times out or fails is put on the list's blacklist by JUCE. */
class OutOfProcessScanner final : public juce::KnownPluginList::CustomScanner
{
public:
    explicit OutOfProcessScanner (juce::File scannerExecutable, int timeoutMs = 60000);

    bool findPluginTypesFor (juce::AudioPluginFormat& format, juce::OwnedArray<juce::PluginDescription>& result,
                             const juce::String& fileOrIdentifier) override;

private:
    juce::File scanner;
    int timeout;
};
} // namespace gc::hosting
