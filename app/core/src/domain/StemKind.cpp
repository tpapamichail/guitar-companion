#include "gc/domain/StemKind.h"

namespace gc
{
namespace
{
    template <typename Enum, std::size_t N>
    std::optional<Enum> parseRaw (std::string_view text, const std::array<Enum, N>& all)
    {
        for (auto value : all)
            if (toString (value) == text)
                return value;
        return std::nullopt;
    }

    constexpr std::array<SeparationMode, 3> allModes { SeparationMode::vocals, SeparationMode::band4, SeparationMode::band6 };
} // namespace

std::string_view toString (StemKind kind)
{
    switch (kind)
    {
        case StemKind::vocals: return "vocals";
        case StemKind::instrumental: return "instrumental";
        case StemKind::drums: return "drums";
        case StemKind::bass: return "bass";
        case StemKind::guitar: return "guitar";
        case StemKind::piano: return "piano";
        case StemKind::other: return "other";
    }
    return "";
}

std::string_view toString (SeparationMode mode)
{
    switch (mode)
    {
        case SeparationMode::vocals: return "vocals";
        case SeparationMode::band4: return "band4";
        case SeparationMode::band6: return "band6";
    }
    return "";
}

std::string_view toString (QualityTier tier)
{
    switch (tier)
    {
        case QualityTier::fast: return "fast";
        case QualityTier::balanced: return "balanced";
        case QualityTier::max: return "max";
        case QualityTier::studio: return "studio";
    }
    return "";
}

std::optional<StemKind> parseStemKind (std::string_view text) { return parseRaw (text, allStemKinds); }
std::optional<SeparationMode> parseSeparationMode (std::string_view text) { return parseRaw (text, allModes); }
std::optional<QualityTier> parseQualityTier (std::string_view text) { return parseRaw (text, allQualityTiers); }
} // namespace gc
