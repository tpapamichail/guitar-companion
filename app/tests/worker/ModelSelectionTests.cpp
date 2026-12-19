// Port of ModelSelectionTests.swift and PracticeExperienceTests
// `goalsPickModeAndAudibleTracks`.
#include <catch2/catch_test_macros.hpp>

#include "gc/domain/ModelSelection.h"

using gc::ModelSelection;
using gc::PracticeGoal;
using gc::PracticePreset;
using gc::QualityTier;
using gc::SeparationMode;
using gc::StemKind;
using gc::worker::SeparationModel;

namespace
{
SeparationModel model (const std::string& id, SeparationMode mode, std::vector<QualityTier> tiers)
{
    return SeparationModel { id, id, "x", mode, { StemKind::vocals }, std::move (tiers), 1, "", false };
}

std::vector<std::string> ids (const std::vector<SeparationModel>& models)
{
    std::vector<std::string> result;
    for (const auto& m : models)
        result.push_back (m.id);
    return result;
}
} // namespace

TEST_CASE ("ModelSelection: only modes offered by a model are available", "[worker][modelselection]")
{
    const ModelSelection s ({ model ("a", SeparationMode::vocals, { QualityTier::balanced }) });
    CHECK (s.availableModes() == std::vector<SeparationMode> { SeparationMode::vocals });
}

TEST_CASE ("ModelSelection: tiers are the union for the mode in canonical order", "[worker][modelselection]")
{
    const ModelSelection s ({ model ("a", SeparationMode::vocals, { QualityTier::max }), model ("b", SeparationMode::vocals, { QualityTier::fast }),
                              model ("c", SeparationMode::band4, { QualityTier::balanced }) });
    CHECK (s.availableTiers (SeparationMode::vocals) == std::vector<QualityTier> { QualityTier::fast, QualityTier::max });
}

TEST_CASE ("ModelSelection: unavailable models do not offer their mode", "[worker][modelselection]")
{
    auto sw = model ("sw", SeparationMode::band6, { QualityTier::balanced });
    sw.isAvailable = false;
    const ModelSelection s ({ model ("a", SeparationMode::vocals, { QualityTier::balanced }), sw });
    CHECK (s.availableModes() == std::vector<SeparationMode> { SeparationMode::vocals });
    CHECK (ids (s.unavailableModels()) == std::vector<std::string> { "sw" });
    CHECK (ids (s.models()) == std::vector<std::string> { "a" });
}

TEST_CASE ("ModelSelection: picks the model for mode and tier", "[worker][modelselection]")
{
    const ModelSelection s ({ model ("a", SeparationMode::vocals, { QualityTier::max }), model ("b", SeparationMode::vocals, { QualityTier::fast, QualityTier::balanced }) });
    REQUIRE (s.model (SeparationMode::vocals, QualityTier::balanced).has_value());
    CHECK (s.model (SeparationMode::vocals, QualityTier::balanced)->id == "b");
    REQUIRE (s.model (SeparationMode::vocals, QualityTier::max).has_value());
    CHECK (s.model (SeparationMode::vocals, QualityTier::max)->id == "a");
    CHECK_FALSE (s.model (SeparationMode::band6, QualityTier::max).has_value());
}

TEST_CASE ("ModelSelection: tier falls back to an offered one for the mode", "[worker][modelselection]")
{
    const ModelSelection s ({ model ("v", SeparationMode::vocals, { QualityTier::balanced }), model ("f", SeparationMode::band4, { QualityTier::fast }),
                              model ("m", SeparationMode::band4, { QualityTier::max }) });
    CHECK (s.tier (SeparationMode::band4, QualityTier::max) == QualityTier::max);
    // "balanced" is not offered for 4 stems: pick the best quality on offer.
    CHECK (s.tier (SeparationMode::band4, QualityTier::balanced) == QualityTier::max);
    CHECK (s.tier (SeparationMode::vocals, QualityTier::fast) == QualityTier::balanced);
    CHECK (s.tier (SeparationMode::band6, QualityTier::balanced) == std::nullopt);
}

TEST_CASE ("ModelSelection: default tier is the highest quality on offer", "[worker][modelselection]")
{
    const ModelSelection s ({ model ("zf", SeparationMode::vocals, { QualityTier::balanced }), model ("sw", SeparationMode::vocals, { QualityTier::max }),
                              model ("f", SeparationMode::band4, { QualityTier::fast }) });
    CHECK (s.defaultTier (SeparationMode::vocals) == QualityTier::max);
    CHECK (s.defaultTier (SeparationMode::band4) == QualityTier::fast);
    CHECK (s.defaultTier (SeparationMode::band6) == std::nullopt);
}

TEST_CASE ("ModelSelection: studio is selectable without changing defaults or fallbacks", "[worker][modelselection]")
{
    const auto studio = QualityTier::studio;
    for (const auto& [mode, standard] : { std::pair { SeparationMode::vocals, QualityTier::max }, std::pair { SeparationMode::band4, QualityTier::max },
                                          std::pair { SeparationMode::band6, QualityTier::balanced } })
    {
        const ModelSelection s ({ model ("studio", mode, { studio }), model ("base", mode, { standard }) });
        CHECK (s.availableTiers (mode) == std::vector<QualityTier> { standard, studio });
        REQUIRE (s.model (mode, studio).has_value());
        CHECK (s.model (mode, studio)->id == "studio");
        CHECK (s.defaultTier (mode) == standard);
        CHECK (s.tier (mode, QualityTier::fast) == standard);
        CHECK (s.tier (mode, studio) == studio);
    }
}

TEST_CASE ("ModelSelection: an unavailable studio notice only applies to the selected mode", "[worker][modelselection]")
{
    auto studio = model ("studio", SeparationMode::vocals, { QualityTier::studio });
    auto band = model ("band", SeparationMode::band6, { QualityTier::balanced });
    studio.isAvailable = false;
    band.isAvailable = false;
    const ModelSelection selection ({ studio, band });
    CHECK (selection.unavailableModels (SeparationMode::vocals) == std::vector<SeparationModel> { studio, band });
    CHECK (selection.unavailableModels (SeparationMode::band4) == std::vector<SeparationModel> { band });
}

TEST_CASE ("PracticeExperience: goals pick mode and audible tracks", "[worker][modelselection]")
{
    const ModelSelection selection ({ model ("guitar", SeparationMode::band6, { QualityTier::balanced }),
                                      model ("backing", SeparationMode::vocals, { QualityTier::balanced, QualityTier::max }),
                                      model ("drums", SeparationMode::band4, { QualityTier::fast, QualityTier::max }) });
    const auto goals = gc::availableGoals (selection);
    REQUIRE_FALSE (goals.empty());
    CHECK (goals.front() == PracticeGoal::playAlong);
    CHECK (gc::modeFor (PracticeGoal::playAlong) == SeparationMode::band6);
    CHECK (gc::modeFor (PracticeGoal::studyGuitar) == SeparationMode::band6);
    CHECK (gc::modeFor (PracticeGoal::rhythm) == SeparationMode::band4);
    CHECK (gc::modeFor (PracticeGoal::backing) == SeparationMode::vocals);
    CHECK (gc::presetFor (PracticeGoal::playAlong) == PracticePreset::guitarPractice);
    CHECK (gc::presetFor (PracticeGoal::studyGuitar) == PracticePreset::guitarSolo);
    CHECK (gc::presetFor (PracticeGoal::rhythm) == PracticePreset::rhythmSection);
    const auto mix = gc::apply (gc::presetFor (PracticeGoal::backing), gc::MixerState ({ StemKind::vocals, StemKind::instrumental }));
    CHECK ((! mix.isRouted (StemKind::vocals) && mix.isRouted (StemKind::instrumental)));
    const ModelSelection limited ({ model ("voice", SeparationMode::vocals, { QualityTier::balanced }) });
    CHECK (gc::availableGoals (limited) == std::vector<PracticeGoal> { PracticeGoal::backing });
}
