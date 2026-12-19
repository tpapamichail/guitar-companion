#include "gc/library/AppPaths.h"

#include <stdexcept>

namespace gc
{
AppPaths::AppPaths (juce::File root) : rootDirectory (std::move (root)) {}

AppPaths::Platform AppPaths::currentPlatform()
{
#if JUCE_MAC
    return Platform::macOS;
#elif JUCE_WINDOWS
    return Platform::windows;
#else
    return Platform::linuxOS;
#endif
}

std::string AppPaths::standardRootPath (Platform platform,
                                        const std::function<std::optional<std::string> (const char*)>& environment,
                                        const std::string& home)
{
    constexpr const char* folder = "GuitarCompanion";
    switch (platform)
    {
        case Platform::macOS: return home + "/Library/Application Support/" + folder;
        case Platform::windows:
        {
            // Not roaming: model weights are gigabytes.
            const auto local = environment ("LOCALAPPDATA");
            const auto base = local && ! local->empty() ? *local : home + "\\AppData\\Local";
            return base + "\\" + folder;
        }
        case Platform::linuxOS:
        {
            const auto xdg = environment ("XDG_DATA_HOME");
            const auto base = xdg && ! xdg->empty() && xdg->front() == '/' ? *xdg : home + "/.local/share";
            return base + "/" + folder;
        }
    }
    return home + "/" + folder;
}

AppPaths AppPaths::standard()
{
    const auto environment = [] (const char* name) -> std::optional<std::string>
    {
        const auto value = juce::SystemStats::getEnvironmentVariable (name, {});
        return value.isEmpty() ? std::nullopt : std::optional<std::string> (value.toStdString());
    };
    const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName().toStdString();
    const juce::File root (juce::String::fromUTF8 (standardRootPath (currentPlatform(), environment, home).c_str()));
    if (! root.createDirectory())
        throw std::runtime_error ("Cannot create the data folder " + root.getFullPathName().toStdString());
    return AppPaths (root);
}

juce::File AppPaths::database() const { return rootDirectory.getChildFile ("library.sqlite"); }
juce::File AppPaths::models() const { return rootDirectory.getChildFile ("Models"); }
juce::File AppPaths::songs() const { return rootDirectory.getChildFile ("Songs"); }
juce::File AppPaths::logs() const { return rootDirectory.getChildFile ("Logs"); }
juce::File AppPaths::workerHome() const { return rootDirectory.getChildFile ("WorkerHome"); }

juce::File AppPaths::songDirectory (const Uuid& id) const
{
    return songs().getChildFile (juce::String (id.upperString()));
}

void AppPaths::createDirectories() const
{
    for (const auto& directory : { rootDirectory, models(), songs(), logs(), workerHome() })
        if (! directory.createDirectory())
            throw std::runtime_error ("Cannot create " + directory.getFullPathName().toStdString());
}
} // namespace gc
