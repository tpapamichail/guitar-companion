#pragma once

#include "gc/library/AppPaths.h"

#include <juce_core/juce_core.h>

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gc::process
{
/** Finds optional command-line tools (FFmpeg, yt-dlp) in well-known install
    locations only: never through a shell or the user's PATH (plan §3 #18). */
class ToolLocator
{
public:
    using Environment = std::function<std::optional<std::string> (const char*)>;

    /** The fixed directories for `platform` (pure, so every OS is testable):
        macOS `/opt/homebrew/bin`, `/usr/local/bin`, `/usr/bin`;
        Linux `/usr/bin`, `/usr/local/bin`, `/snap/bin`;
        Windows `%LOCALAPPDATA%\Microsoft\WinGet\Links`, `%ProgramData%\chocolatey\bin`,
        `%USERPROFILE%\scoop\shims`, `%ProgramFiles%\ffmpeg\bin` (skipped when the
        variable is unset or not absolute). */
    static std::vector<std::string> standardDirectoryPaths (AppPaths::Platform platform, const Environment& environment);

    /** The fixed directories of the running OS. */
    static std::vector<juce::File> standardDirectories();

    static std::optional<juce::File> ffmpeg (const std::vector<juce::File>& directories = standardDirectories());
    /** yt-dlp for the optional URL import (installed separately). */
    static std::optional<juce::File> ytDlp (const std::vector<juce::File>& directories = standardDirectories());

    /** The first executable `name` (`name.exe` on Windows) in `directories`. */
    static std::optional<juce::File> tool (std::string_view name, const std::vector<juce::File>& directories);

    /** True for an existing regular file the user may execute (on Windows:
        any existing file). */
    static bool isExecutableFile (const juce::File& file);
};
} // namespace gc::process
