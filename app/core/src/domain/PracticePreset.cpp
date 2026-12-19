#include "gc/domain/PracticePreset.h"

#include <algorithm>

namespace gc
{
namespace
{
    bool contains (const std::vector<StemKind>& stems, StemKind kind)
    {
        return std::find (stems.begin(), stems.end(), kind) != stems.end();
    }
} // namespace

std::string_view toString (PracticePreset preset)
{
    switch (preset)
    {
        case PracticePreset::originalMix: return "originalMix";
        case PracticePreset::vocalsOnly: return "vocalsOnly";
        case PracticePreset::guitarPractice: return "guitarPractice";
        case PracticePreset::rhythmSection: return "rhythmSection";
        case PracticePreset::guitarSolo: return "guitarSolo";
        case PracticePreset::withoutVocals: return "withoutVocals";
    }
    return "";
}

std::optional<PracticePreset> parsePracticePreset (std::string_view text)
{
    for (auto preset : allPracticePresets)
        if (toString (preset) == text)
            return preset;
    return std::nullopt;
}

std::vector<StemKind> requiredStems (PracticePreset preset)
{
    switch (preset)
    {
        case PracticePreset::originalMix: return {};
        case PracticePreset::vocalsOnly:
        case PracticePreset::withoutVocals: return { StemKind::vocals };
        case PracticePreset::guitarPractice:
        case PracticePreset::guitarSolo: return { StemKind::guitar };
        case PracticePreset::rhythmSection: return { StemKind::drums, StemKind::bass };
    }
    return {};
}

std::vector<StemKind> missingStems (PracticePreset preset, const std::vector<StemKind>& stems)
{
    std::vector<StemKind> missing;
    for (auto kind : requiredStems (preset))
        if (! contains (stems, kind))
            missing.push_back (kind);
    return missing;
}

bool isAudible (PracticePreset preset, StemKind kind)
{
    switch (preset)
    {
        case PracticePreset::originalMix: return true;
        case PracticePreset::vocalsOnly: return kind == StemKind::vocals;
        case PracticePreset::withoutVocals: return kind != StemKind::vocals;
        case PracticePreset::guitarPractice: return kind != StemKind::guitar;
        case PracticePreset::rhythmSection: return kind == StemKind::drums || kind == StemKind::bass;
        case PracticePreset::guitarSolo: return kind == StemKind::guitar;
    }
    return true;
}

MixerState apply (PracticePreset preset, const MixerState& mixer)
{
    auto result = mixer;
    for (auto kind : mixer.stems())
    {
        result[kind].isSoloed = false;
        result[kind].isMuted = ! isAudible (preset, kind);
    }
    return result;
}

std::optional<PracticePreset> matchingPreset (const MixerState& mixer)
{
    const auto stems = mixer.stems();
    for (auto preset : allPracticePresets)
    {
        const auto matches = std::all_of (stems.begin(), stems.end(),
                                          [&] (StemKind kind) { return isAudible (preset, kind) == mixer.isRouted (kind); });
        if (missingStems (preset, stems).empty() && matches)
            return preset;
    }
    return std::nullopt;
}

std::vector<PracticePreset> quickMixes (const std::vector<StemKind>& stems)
{
    const std::vector<PracticePreset> choices =
        contains (stems, StemKind::guitar)
            ? std::vector<PracticePreset> { PracticePreset::originalMix, PracticePreset::guitarPractice, PracticePreset::guitarSolo }
            : std::vector<PracticePreset> { PracticePreset::originalMix,
                                            contains (stems, StemKind::instrumental) ? PracticePreset::withoutVocals
                                                                                     : PracticePreset::rhythmSection,
                                            PracticePreset::vocalsOnly };
    std::vector<PracticePreset> available;
    for (auto preset : choices)
        if (missingStems (preset, stems).empty())
            available.push_back (preset);
    return available;
}
} // namespace gc
