#pragma once

#include <string>

namespace gc::support
{
/** Versions of the libraries linked into gc_core, as "<name> <version>" lines. */
struct LibraryVersions
{
    std::string juce;     ///< e.g. "8.0.18"
    std::string sqlite;   ///< e.g. "3.55.0"
    std::string taglib;   ///< e.g. "2.3.2"
    std::string utf8proc; ///< e.g. "2.12.0"
    std::string json;     ///< e.g. "3.12.0"
};

/** Returns the versions compiled into this build (shown in "About" and logs). */
LibraryVersions libraryVersions();
} // namespace gc::support
