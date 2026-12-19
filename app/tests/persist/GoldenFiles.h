#pragma once

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace gc::test
{
inline std::filesystem::path goldenPath (const std::string& name)
{
    return std::filesystem::path (GC_TEST_FIXTURES_DIR) / "golden" / std::filesystem::path (name);
}

/** The bytes of app/tests/fixtures/golden/<name>; empty when missing. */
inline std::string readGolden (const std::string& name)
{
    std::ifstream in (goldenPath (name), std::ios::binary);
    std::ostringstream bytes;
    bytes << in.rdbuf();
    return bytes.str();
}

/** Set GC_UPDATE_GOLDEN=1 to rewrite the C++-written fixtures in golden/cpp,
    then run app/tools/swift-compat/run.sh verify. */
inline bool updatingGolden()
{
    const char* flag = std::getenv ("GC_UPDATE_GOLDEN");
    return flag != nullptr && std::string (flag) == "1";
}

inline void writeGolden (const std::string& name, const std::string& bytes)
{
    const auto path = goldenPath (name);
    std::filesystem::create_directories (path.parent_path());
    std::ofstream (path, std::ios::binary) << bytes;
}
} // namespace gc::test
