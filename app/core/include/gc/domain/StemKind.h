#pragma once

#include <array>
#include <optional>
#include <string_view>

namespace gc
{
/** Canonical stem identifiers shared with the worker protocol. The enumerator
    order is the display/mixer order (Swift `StemKind: Comparable`), so
    `std::map<StemKind, …>` iterates in that order. */
enum class StemKind
{
    vocals,
    instrumental,
    drums,
    bass,
    guitar,
    piano,
    other
};

inline constexpr std::array<StemKind, 7> allStemKinds { StemKind::vocals, StemKind::instrumental, StemKind::drums,
                                                        StemKind::bass,   StemKind::guitar,       StemKind::piano,
                                                        StemKind::other };

/** Separation modes. A model declares exactly one. */
enum class SeparationMode
{
    vocals, ///< vocals + instrumental
    band4,  ///< vocals, drums, bass, other
    band6   ///< vocals, drums, bass, guitar, piano, other
};

enum class QualityTier
{
    fast,
    balanced,
    max,
    studio
};

inline constexpr std::array<QualityTier, 4> allQualityTiers { QualityTier::fast, QualityTier::balanced,
                                                              QualityTier::max, QualityTier::studio };

/** Raw values as persisted and used by the worker protocol. */
std::string_view toString (StemKind kind);
std::string_view toString (SeparationMode mode);
std::string_view toString (QualityTier tier);

std::optional<StemKind> parseStemKind (std::string_view text);
std::optional<SeparationMode> parseSeparationMode (std::string_view text);
std::optional<QualityTier> parseQualityTier (std::string_view text);
} // namespace gc
