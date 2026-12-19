#pragma once

#include "gc/domain/PracticePreset.h"
#include "gc/domain/StemKind.h"
#include "gc/worker/WorkerProtocol.h"

#include <array>
#include <optional>
#include <vector>

namespace gc
{
/** Which separation modes and quality presets the installed catalog can
    actually deliver. The UI never offers anything outside this. */
class ModelSelection
{
public:
    explicit ModelSelection (const std::vector<worker::SeparationModel>& catalog);

    /** Models that can run now. Unavailable ones are listed separately so the
        UI can explain why a mode is missing instead of silently hiding it. */
    const std::vector<worker::SeparationModel>& models() const { return available; }
    const std::vector<worker::SeparationModel>& unavailableModels() const { return unavailable; }

    /** Explain missing modes globally, but only show one Studio notice. */
    std::vector<worker::SeparationModel> unavailableModels (SeparationMode mode) const;

    std::vector<SeparationMode> availableModes() const;
    std::vector<QualityTier> availableTiers (SeparationMode mode) const;
    std::optional<worker::SeparationModel> model (SeparationMode mode, QualityTier tier) const;

    /** Studio can require several large downloads. Keep it opt-in. */
    std::optional<QualityTier> defaultTier (SeparationMode mode) const;

    /** The preferred tier when the mode offers it, otherwise the usual default. */
    std::optional<QualityTier> tier (SeparationMode mode, QualityTier preferred) const;

private:
    std::vector<worker::SeparationModel> available;
    std::vector<worker::SeparationModel> unavailable;
};

/** A musical intent determines both the separation job and the initial routing. */
enum class PracticeGoal
{
    playAlong,
    studyGuitar,
    backing,
    rhythm
};

inline constexpr std::array<PracticeGoal, 4> allPracticeGoals { PracticeGoal::playAlong, PracticeGoal::studyGuitar,
                                                                PracticeGoal::backing, PracticeGoal::rhythm };

SeparationMode modeFor (PracticeGoal goal);
PracticePreset presetFor (PracticeGoal goal);

/** Goals whose mode the selection offers, in `allPracticeGoals` order. */
std::vector<PracticeGoal> availableGoals (const ModelSelection& selection);
} // namespace gc
