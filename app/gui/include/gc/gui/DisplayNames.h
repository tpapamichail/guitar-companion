#pragma once

#include "gc/domain/PracticePreset.h"
#include "gc/domain/StemKind.h"

#include <juce_core/juce_core.h>

namespace gc::gui
{
/** Translated names for domain enums (the Swift `localizedName` extensions).
    SeparationStage names follow with the worker UI (WP14). */
juce::String displayName (StemKind stem);
juce::String displayName (SeparationMode mode);
juce::String displayName (QualityTier tier);
juce::String displayName (PracticePreset preset);
} // namespace gc::gui
