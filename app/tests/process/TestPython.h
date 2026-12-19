#pragma once

// A Python 3 interpreter for tests that need a real child process (the stub
// worker, argv/environment probes). Order: GC_TEST_PYTHON, well-known
// locations, then PATH (skipping the Windows Store alias, which only opens
// the Store). Tests SKIP when none is found.

#include <juce_core/juce_core.h>

#include <cstdlib>

#include <map>
#include <optional>
#include <string>

namespace gc::test
{
inline std::optional<juce::File> python()
{
    const auto override = juce::SystemStats::getEnvironmentVariable ("GC_TEST_PYTHON", {});
    if (override.isNotEmpty() && juce::File (override).existsAsFile())
        return juce::File (override);

#if JUCE_WINDOWS
    const juce::StringArray names { "python.exe", "python3.exe" };
#else
    for (const auto* path : { "/usr/bin/python3", "/opt/homebrew/bin/python3", "/usr/local/bin/python3" })
        if (juce::File (path).existsAsFile())
            return juce::File (path);
    const juce::StringArray names { "python3" };
#endif
#if JUCE_WINDOWS
    const char* pathSeparator = ";";
#else
    const char* pathSeparator = ":";
#endif
    juce::StringArray directories;
    directories.addTokens (juce::SystemStats::getEnvironmentVariable ("PATH", {}), pathSeparator, "\"");
    for (const auto& directory : directories)
    {
        if (directory.isEmpty() || ! juce::File::isAbsolutePath (directory) || directory.containsIgnoreCase ("WindowsApps"))
            continue;
        for (const auto& name : names)
            if (const auto candidate = juce::File (directory).getChildFile (name); candidate.existsAsFile())
                return candidate;
    }
    return std::nullopt;
}

/** The environment a Python child needs to start at all, on top of a test's
    own variables (Windows Python needs SYSTEMROOT). */
inline std::map<std::string, std::string> minimalPythonEnvironment()
{
    std::map<std::string, std::string> environment;
#if JUCE_WINDOWS
    environment["SYSTEMROOT"] = juce::SystemStats::getEnvironmentVariable ("SYSTEMROOT", "C:\\Windows").toStdString();
#endif
    return environment;
}
/** Sets (or with `nullptr`, removes) a variable of the test process itself. */
inline void setEnvironmentVariable (const char* name, const char* value)
{
#if JUCE_WINDOWS
    _putenv_s (name, value != nullptr ? value : "");
#else
    if (value != nullptr)
        ::setenv (name, value, 1);
    else
        ::unsetenv (name);
#endif
}
} // namespace gc::test
