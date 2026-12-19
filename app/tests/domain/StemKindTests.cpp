#include <catch2/catch_test_macros.hpp>

#include "gc/domain/StemKind.h"

#include <string>
#include <vector>

TEST_CASE ("StemKind raw values and display order", "[domain][stemkind]")
{
    const std::vector<std::string> raw { "vocals", "instrumental", "drums", "bass", "guitar", "piano", "other" };
    for (std::size_t i = 0; i < raw.size(); ++i)
    {
        CHECK (gc::toString (gc::allStemKinds[i]) == raw[i]);
        CHECK (gc::parseStemKind (raw[i]) == gc::allStemKinds[i]);
    }
    CHECK (gc::StemKind::vocals < gc::StemKind::other);
    CHECK_FALSE (gc::parseStemKind ("Vocals").has_value());
}

TEST_CASE ("SeparationMode and QualityTier raw values", "[domain][stemkind]")
{
    CHECK (gc::toString (gc::SeparationMode::band4) == "band4");
    CHECK (gc::parseSeparationMode ("band6") == gc::SeparationMode::band6);
    CHECK (gc::parseSeparationMode ("vocals") == gc::SeparationMode::vocals);
    CHECK_FALSE (gc::parseSeparationMode ("band5").has_value());
    const std::vector<std::string> tiers { "fast", "balanced", "max", "studio" };
    for (std::size_t i = 0; i < tiers.size(); ++i)
    {
        CHECK (gc::toString (gc::allQualityTiers[i]) == tiers[i]);
        CHECK (gc::parseQualityTier (tiers[i]) == gc::allQualityTiers[i]);
    }
    CHECK_FALSE (gc::parseQualityTier ("ultra").has_value());
}
