#include "gc/support/LibraryVersions.h"

#include <juce_core/juce_core.h>
#include <nlohmann/json.hpp>
#include <sqlite3.h>
#include <taglib/tstring.h>
#include <taglib/tversionnumber.h>
#include <utf8proc.h>

namespace gc::support
{
LibraryVersions libraryVersions()
{
    LibraryVersions versions;
    versions.juce = std::to_string (JUCE_MAJOR_VERSION) + "." + std::to_string (JUCE_MINOR_VERSION)
                  + "." + std::to_string (JUCE_BUILDNUMBER);
    versions.sqlite = sqlite3_libversion();
    versions.taglib = TagLib::runtimeVersion().toString().to8Bit();
    versions.utf8proc = utf8proc_version();
    versions.json = std::to_string (NLOHMANN_JSON_VERSION_MAJOR) + "."
                  + std::to_string (NLOHMANN_JSON_VERSION_MINOR) + "."
                  + std::to_string (NLOHMANN_JSON_VERSION_PATCH);
    return versions;
}
} // namespace gc::support
