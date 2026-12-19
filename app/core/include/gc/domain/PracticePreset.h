#pragma once

#include "gc/domain/MixerState.h"

#include <array>
#include <optional>
#include <string_view>
#include <vector>

namespace gc
{
/** Built-in practice mixes. A preset only changes which stems are audible; the
    user's volumes and pans are kept. Anything else is a custom mix. */
enum class PracticePreset
{
    originalMix,
    vocalsOnly,
    guitarPractice,
    rhythmSection,
    guitarSolo,
    withoutVocals
};

inline constexpr std::array<PracticePreset, 6> allPracticePresets {
    PracticePreset::originalMix,   PracticePreset::vocalsOnly, PracticePreset::guitarPractice,
    PracticePreset::rhythmSection, PracticePreset::guitarSolo, PracticePreset::withoutVocals
};

std::string_view toString (PracticePreset preset);
std::optional<PracticePreset> parsePracticePreset (std::string_view text);

/** Stems that must exist for the preset to make sense. */
std::vector<StemKind> requiredStems (PracticePreset preset);
std::vector<StemKind> missingStems (PracticePreset preset, const std::vector<StemKind>& stems);
bool isAudible (PracticePreset preset, StemKind kind);
MixerState apply (PracticePreset preset, const MixerState& mixer);
/** The preset whose audible set equals the mixer's, if any. */
std::optional<PracticePreset> matchingPreset (const MixerState& mixer);
std::vector<PracticePreset> quickMixes (const std::vector<StemKind>& stems);
} // namespace gc
