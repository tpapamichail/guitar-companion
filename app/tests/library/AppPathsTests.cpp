// Port of AppPathsTests (LibraryStoreTests.swift) plus the per-OS roots of plan §4.6.
#include <catch2/catch_test_macros.hpp>

#include "gc/library/AppPaths.h"

#include <map>

using gc::AppPaths;

namespace
{
std::function<std::optional<std::string> (const char*)> environment (std::map<std::string, std::string> values)
{
    return [values] (const char* name) -> std::optional<std::string>
    {
        const auto found = values.find (name);
        return found != values.end() ? std::optional<std::string> (found->second) : std::nullopt;
    };
}
} // namespace

TEST_CASE ("AppPaths: layout is rooted at the given directory", "[library][apppaths]")
{
    const auto root = juce::File::createTempFile ("gc-tests");
    const AppPaths paths (root);
    paths.createDirectories();
    const auto id = gc::Uuid::random();
    CHECK (paths.database() == root.getChildFile ("library.sqlite"));
    CHECK (paths.models().getFileName() == "Models");
    CHECK (paths.songDirectory (id) == root.getChildFile ("Songs").getChildFile (juce::String (id.upperString())));
    CHECK (paths.songs().isDirectory());
    CHECK (paths.models().isDirectory());
    CHECK (paths.logs() == root.getChildFile ("Logs"));
    CHECK (paths.logs().isDirectory());
    CHECK (paths.workerHome() == root.getChildFile ("WorkerHome"));
    CHECK (paths.workerHome().isDirectory());
    CHECK (root.deleteRecursively());
}

TEST_CASE ("AppPaths: per-OS data roots", "[library][apppaths]")
{
    using P = AppPaths::Platform;
    CHECK (AppPaths::standardRootPath (P::macOS, environment ({}), "/Users/me")
           == "/Users/me/Library/Application Support/GuitarCompanion");
    CHECK (AppPaths::standardRootPath (P::windows, environment ({ { "LOCALAPPDATA", "C:\\Users\\me\\AppData\\Local" } }), "C:\\Users\\me")
           == "C:\\Users\\me\\AppData\\Local\\GuitarCompanion");
    CHECK (AppPaths::standardRootPath (P::windows, environment ({}), "C:\\Users\\me")
           == "C:\\Users\\me\\AppData\\Local\\GuitarCompanion");
    CHECK (AppPaths::standardRootPath (P::linuxOS, environment ({ { "XDG_DATA_HOME", "/data/me" } }), "/home/me")
           == "/data/me/GuitarCompanion");
    CHECK (AppPaths::standardRootPath (P::linuxOS, environment ({}), "/home/me") == "/home/me/.local/share/GuitarCompanion");
    // The XDG spec says relative and empty values are ignored.
    CHECK (AppPaths::standardRootPath (P::linuxOS, environment ({ { "XDG_DATA_HOME", "relative" } }), "/home/me")
           == "/home/me/.local/share/GuitarCompanion");
    CHECK (AppPaths::standardRootPath (P::linuxOS, environment ({ { "XDG_DATA_HOME", "" } }), "/home/me")
           == "/home/me/.local/share/GuitarCompanion");
}

TEST_CASE ("AppPaths: the current platform's root ends in GuitarCompanion", "[library][apppaths]")
{
    const auto path = AppPaths::standardRootPath (AppPaths::currentPlatform(),
                                                  [] (const char* name) -> std::optional<std::string>
                                                  {
                                                      const auto value = juce::SystemStats::getEnvironmentVariable (name, {});
                                                      return value.isEmpty() ? std::nullopt : std::optional<std::string> (value.toStdString());
                                                  },
                                                  juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName().toStdString());
    CHECK (juce::File (juce::String (path)).getFileName() == "GuitarCompanion");
#if JUCE_MAC
    CHECK (AppPaths::currentPlatform() == AppPaths::Platform::macOS);
#elif JUCE_WINDOWS
    CHECK (AppPaths::currentPlatform() == AppPaths::Platform::windows);
#else
    CHECK (AppPaths::currentPlatform() == AppPaths::Platform::linuxOS);
#endif
}
