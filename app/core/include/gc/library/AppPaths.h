#pragma once

#include "gc/support/Uuid.h"

#include <juce_core/juce_core.h>

#include <functional>
#include <optional>
#include <string>

namespace gc
{
/** On-disk layout. Everything lives under one root so tests can relocate it.

        <root>/library.sqlite
        <root>/Models/                       downloaded model weights
        <root>/Logs/                         worker log
        <root>/WorkerHome/                   the worker's $HOME
        <root>/Songs/<UPPER-UUID>/           one directory per song
*/
class AppPaths
{
public:
    enum class Platform
    {
        macOS,
        windows,
        linuxOS // "linux" is a predefined macro in GNU mode
    };

    explicit AppPaths (juce::File root);

    /** The per-OS data root (plan §4.6), created if missing.
        @throws std::runtime_error when it cannot be created. */
    static AppPaths standard();

    /** The data root path for `platform`, given environment lookup and the home
        directory (pure, so every OS's rule is testable everywhere):
        macOS `~/Library/Application Support/GuitarCompanion`,
        Windows `%LOCALAPPDATA%\GuitarCompanion` (fallback `~\AppData\Local`),
        Linux `$XDG_DATA_HOME/GuitarCompanion` when absolute, else `~/.local/share/GuitarCompanion`. */
    static std::string standardRootPath (Platform platform,
                                         const std::function<std::optional<std::string> (const char*)>& environment,
                                         const std::string& home);
    static Platform currentPlatform();

    const juce::File& root() const { return rootDirectory; }
    juce::File database() const;
    juce::File models() const;
    juce::File songs() const;
    juce::File logs() const;
    /** `$HOME` for the worker, so third-party caches stay inside the app's folder. */
    juce::File workerHome() const;
    juce::File songDirectory (const Uuid& id) const;

    /** @throws std::runtime_error when a directory cannot be created. */
    void createDirectories() const;

private:
    juce::File rootDirectory;
};
} // namespace gc
