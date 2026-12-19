#include "gc/process/ToolLocator.h"

#include <cctype>

#if ! JUCE_WINDOWS
    #include <unistd.h>
#endif

namespace gc::process
{
namespace
{
bool isAbsoluteWindowsPath (const std::string& path)
{
    // Drive-letter (C:\) or UNC (\\server\share) paths only.
    return (path.size() >= 3 && std::isalpha (static_cast<unsigned char> (path[0])) && path[1] == ':' && (path[2] == '\\' || path[2] == '/'))
           || (path.size() >= 3 && path[0] == '\\' && path[1] == '\\');
}

std::string joinWindows (std::string base, const char* rest)
{
    while (! base.empty() && (base.back() == '\\' || base.back() == '/'))
        base.pop_back();
    return base + "\\" + rest;
}
} // namespace

std::vector<std::string> ToolLocator::standardDirectoryPaths (AppPaths::Platform platform, const Environment& environment)
{
    switch (platform)
    {
        case AppPaths::Platform::macOS: return { "/opt/homebrew/bin", "/usr/local/bin", "/usr/bin" };
        case AppPaths::Platform::linuxOS: return { "/usr/bin", "/usr/local/bin", "/snap/bin" };
        case AppPaths::Platform::windows:
        {
            std::vector<std::string> result;
            for (const auto& [variable, rest] : { std::pair { "LOCALAPPDATA", "Microsoft\\WinGet\\Links" }, std::pair { "ProgramData", "chocolatey\\bin" },
                                                  std::pair { "USERPROFILE", "scoop\\shims" }, std::pair { "ProgramFiles", "ffmpeg\\bin" } })
                if (const auto base = environment (variable); base && isAbsoluteWindowsPath (*base))
                    result.push_back (joinWindows (*base, rest));
            return result;
        }
    }
    return {};
}

std::vector<juce::File> ToolLocator::standardDirectories()
{
    const auto paths = standardDirectoryPaths (AppPaths::currentPlatform(), [] (const char* name) -> std::optional<std::string>
                                               {
                                                   const auto value = juce::SystemStats::getEnvironmentVariable (name, {});
                                                   return value.isEmpty() ? std::nullopt : std::optional<std::string> (value.toStdString());
                                               });
    std::vector<juce::File> result;
    for (const auto& path : paths)
        result.emplace_back (juce::String (juce::CharPointer_UTF8 (path.c_str())));
    return result;
}

std::optional<juce::File> ToolLocator::ffmpeg (const std::vector<juce::File>& directories) { return tool ("ffmpeg", directories); }
std::optional<juce::File> ToolLocator::ytDlp (const std::vector<juce::File>& directories) { return tool ("yt-dlp", directories); }

std::optional<juce::File> ToolLocator::tool (std::string_view name, const std::vector<juce::File>& directories)
{
    auto fileName = juce::String (juce::CharPointer_UTF8 (std::string (name).c_str()));
#if JUCE_WINDOWS
    fileName << ".exe";
#endif
    for (const auto& directory : directories)
        if (const auto candidate = directory.getChildFile (fileName); isExecutableFile (candidate))
            return candidate;
    return std::nullopt;
}

bool ToolLocator::isExecutableFile (const juce::File& file)
{
    if (! file.existsAsFile())
        return false;
#if JUCE_WINDOWS
    return true;
#else
    return ::access (file.getFullPathName().toRawUTF8(), X_OK) == 0;
#endif
}
} // namespace gc::process
