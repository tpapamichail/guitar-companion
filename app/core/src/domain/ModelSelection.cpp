#include "gc/domain/ModelSelection.h"

#include <algorithm>

namespace gc
{
namespace
{
bool offers (const worker::SeparationModel& model, QualityTier tier)
{
    return std::find (model.qualityTiers.begin(), model.qualityTiers.end(), tier) != model.qualityTiers.end();
}
} // namespace

ModelSelection::ModelSelection (const std::vector<worker::SeparationModel>& catalog)
{
    for (const auto& model : catalog)
        (model.isAvailable ? available : unavailable).push_back (model);
}

std::vector<worker::SeparationModel> ModelSelection::unavailableModels (SeparationMode mode) const
{
    std::vector<worker::SeparationModel> result;
    for (const auto& model : unavailable)
        if (model.mode == mode || ! offers (model, QualityTier::studio))
            result.push_back (model);
    return result;
}

std::vector<SeparationMode> ModelSelection::availableModes() const
{
    std::vector<SeparationMode> result;
    for (auto mode : { SeparationMode::vocals, SeparationMode::band4, SeparationMode::band6 })
        if (std::any_of (available.begin(), available.end(), [mode] (const auto& model) { return model.mode == mode; }))
            result.push_back (mode);
    return result;
}

std::vector<QualityTier> ModelSelection::availableTiers (SeparationMode mode) const
{
    std::vector<QualityTier> result;
    for (auto tier : allQualityTiers)
        if (model (mode, tier))
            result.push_back (tier);
    return result;
}

std::optional<worker::SeparationModel> ModelSelection::model (SeparationMode mode, QualityTier tier) const
{
    const auto found = std::find_if (available.begin(), available.end(),
                                     [&] (const auto& model) { return model.mode == mode && offers (model, tier); });
    if (found == available.end())
        return std::nullopt;
    return *found;
}

std::optional<QualityTier> ModelSelection::defaultTier (SeparationMode mode) const
{
    const auto tiers = availableTiers (mode);
    const auto standard = std::find_if (tiers.rbegin(), tiers.rend(), [] (QualityTier tier) { return tier != QualityTier::studio; });
    if (standard != tiers.rend())
        return *standard;
    if (! tiers.empty())
        return tiers.back();
    return std::nullopt;
}

std::optional<QualityTier> ModelSelection::tier (SeparationMode mode, QualityTier preferred) const
{
    const auto tiers = availableTiers (mode);
    if (std::find (tiers.begin(), tiers.end(), preferred) != tiers.end())
        return preferred;
    return defaultTier (mode);
}

SeparationMode modeFor (PracticeGoal goal)
{
    switch (goal)
    {
        case PracticeGoal::playAlong:
        case PracticeGoal::studyGuitar: return SeparationMode::band6;
        case PracticeGoal::backing: return SeparationMode::vocals;
        case PracticeGoal::rhythm: return SeparationMode::band4;
    }
    return SeparationMode::band6;
}

PracticePreset presetFor (PracticeGoal goal)
{
    switch (goal)
    {
        case PracticeGoal::playAlong: return PracticePreset::guitarPractice;
        case PracticeGoal::studyGuitar: return PracticePreset::guitarSolo;
        case PracticeGoal::backing: return PracticePreset::withoutVocals;
        case PracticeGoal::rhythm: return PracticePreset::rhythmSection;
    }
    return PracticePreset::guitarPractice;
}

std::vector<PracticeGoal> availableGoals (const ModelSelection& selection)
{
    const auto modes = selection.availableModes();
    std::vector<PracticeGoal> result;
    for (auto goal : allPracticeGoals)
        if (std::find (modes.begin(), modes.end(), modeFor (goal)) != modes.end())
            result.push_back (goal);
    return result;
}
} // namespace gc
