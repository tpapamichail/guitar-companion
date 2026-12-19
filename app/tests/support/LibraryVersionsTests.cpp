#include <catch2/catch_test_macros.hpp>

#include "gc/support/LibraryVersions.h"

TEST_CASE ("libraryVersions reports the pinned dependency versions", "[support]")
{
    const auto versions = gc::support::libraryVersions();
    CHECK (versions.juce == "8.0.18");
    CHECK (versions.sqlite == "3.55.0");
    CHECK (versions.taglib == "2.3.2");
    CHECK (versions.utf8proc == "2.12.0");
    CHECK (versions.json == "3.12.0");
}
