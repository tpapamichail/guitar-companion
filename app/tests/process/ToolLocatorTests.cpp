// Port of ExportOptionsTests `toolLocatorSearchesOnlyTheGivenDirectories`
// plus the per-OS directories of plan §3 #18.
#include <catch2/catch_test_macros.hpp>

#include "gc/process/ToolLocator.h"

#include <map>

using gc::AppPaths;
using gc::process::ToolLocator;

namespace
{
ToolLocator::Environment environment (std::map<std::string, std::string> values)
{
    return [values] (const char* name) -> std::optional<std::string>
    {
        const auto found = values.find (name);
        return found != values.end() ? std::optional<std::string> (found->second) : std::nullopt;
    };
}

struct TempDir
{
    juce::File dir = juce::File::createTempFile ("gc-tools");
    TempDir() { dir.createDirectory(); }
    ~TempDir() { dir.deleteRecursively(); }
};

juce::File makeTool (const juce::File& dir, const juce::String& name, bool executable)
{
#if JUCE_WINDOWS
    const auto file = dir.getChildFile (name + ".exe");
#else
    const auto file = dir.getChildFile (name);
#endif
    file.replaceWithText ("#!/bin/sh\n");
    file.setExecutePermission (executable);
    return file;
}
} // namespace

TEST_CASE ("ToolLocator: searches only the given directories", "[process][toollocator]")
{
    TempDir temp;
    CHECK (ToolLocator::ffmpeg ({ temp.dir }) == std::nullopt);
    const auto tool = makeTool (temp.dir, "ffmpeg", true);
    CHECK (ToolLocator::ffmpeg ({ temp.dir }) == tool);
    CHECK (ToolLocator::ytDlp ({ temp.dir }) == std::nullopt);
    const auto ytDlp = makeTool (temp.dir, "yt-dlp", true);
    CHECK (ToolLocator::ytDlp ({ temp.dir }) == ytDlp);
}

TEST_CASE ("ToolLocator: the first directory holding the tool wins", "[process][toollocator]")
{
    TempDir first, second;
    const auto later = makeTool (second.dir, "ffmpeg", true);
    CHECK (ToolLocator::tool ("ffmpeg", { first.dir, second.dir }) == later);
    const auto earlier = makeTool (first.dir, "ffmpeg", true);
    CHECK (ToolLocator::tool ("ffmpeg", { first.dir, second.dir }) == earlier);
}

#if ! JUCE_WINDOWS
TEST_CASE ("ToolLocator: a file without execute permission is not a tool", "[process][toollocator]")
{
    TempDir temp;
    makeTool (temp.dir, "ffmpeg", false);
    CHECK (ToolLocator::ffmpeg ({ temp.dir }) == std::nullopt);
    temp.dir.getChildFile ("yt-dlp").createDirectory();
    CHECK (ToolLocator::ytDlp ({ temp.dir }) == std::nullopt);
}
#endif

TEST_CASE ("ToolLocator: fixed directories per OS, never PATH", "[process][toollocator]")
{
    const auto env = environment ({ { "PATH", "/evil/bin" },
                                    { "LOCALAPPDATA", "C:\\Users\\u\\AppData\\Local" },
                                    { "ProgramData", "C:\\ProgramData" },
                                    { "USERPROFILE", "C:\\Users\\u" },
                                    { "ProgramFiles", "C:\\Program Files" } });
    CHECK (ToolLocator::standardDirectoryPaths (AppPaths::Platform::macOS, env) == std::vector<std::string> { "/opt/homebrew/bin", "/usr/local/bin", "/usr/bin" });
    CHECK (ToolLocator::standardDirectoryPaths (AppPaths::Platform::linuxOS, env) == std::vector<std::string> { "/usr/bin", "/usr/local/bin", "/snap/bin" });
    CHECK (ToolLocator::standardDirectoryPaths (AppPaths::Platform::windows, env)
           == std::vector<std::string> { "C:\\Users\\u\\AppData\\Local\\Microsoft\\WinGet\\Links", "C:\\ProgramData\\chocolatey\\bin",
                                         "C:\\Users\\u\\scoop\\shims", "C:\\Program Files\\ffmpeg\\bin" });
    // Unset or relative variables drop their directory instead of searching the working directory.
    CHECK (ToolLocator::standardDirectoryPaths (AppPaths::Platform::windows, environment ({ { "ProgramData", "C:\\ProgramData" }, { "USERPROFILE", "relative" } }))
           == std::vector<std::string> { "C:\\ProgramData\\chocolatey\\bin" });
}

TEST_CASE ("ToolLocator: the running OS uses its fixed directories", "[process][toollocator]")
{
    const auto directories = ToolLocator::standardDirectories();
    const auto expected = ToolLocator::standardDirectoryPaths (AppPaths::currentPlatform(), [] (const char* name) -> std::optional<std::string>
                                                               {
                                                                   const auto value = juce::SystemStats::getEnvironmentVariable (name, {});
                                                                   return value.isEmpty() ? std::nullopt : std::optional<std::string> (value.toStdString());
                                                               });
#if ! JUCE_WINDOWS
    CHECK (directories.size() == 3);
#endif
    REQUIRE (directories.size() == expected.size());
    for (std::size_t i = 0; i < directories.size(); ++i)
        CHECK (directories[i].getFullPathName().toStdString() == expected[i]);
}
