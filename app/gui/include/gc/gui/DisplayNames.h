#pragma once

#include "gc/domain/PracticePreset.h"
#include "gc/domain/StemKind.h"
#include "gc/worker/WorkerProtocol.h"

#include <juce_core/juce_core.h>

namespace gc::gui
{
/** Translated names for domain enums (the Swift `localizedName` extensions).
    The separation stage names the processor: "on the CPU" when the worker
    runs on the CPU, "on the GPU" otherwise (the Swift app always said GPU). */
juce::String displayName (StemKind stem);
juce::String displayName (SeparationMode mode);
juce::String displayName (QualityTier tier);
juce::String displayName (PracticePreset preset);
juce::String displayName (worker::SeparationStage stage, const std::string& device = {});
} // namespace gc::gui
