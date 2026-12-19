#include "gc/gui/DisplayNames.h"

#include "gc/support/Localization.h"

namespace gc::gui
{
juce::String displayName (StemKind stem)
{
    switch (stem)
    {
        case StemKind::vocals: return gc::tr ("Vocals");
        case StemKind::instrumental: return gc::tr ("Instrumental");
        case StemKind::drums: return gc::tr ("Drums");
        case StemKind::bass: return gc::tr ("Bass");
        case StemKind::guitar: return gc::tr ("Guitar");
        case StemKind::piano: return gc::tr ("Piano");
        case StemKind::other: return gc::tr ("Other");
    }
    return {};
}

juce::String displayName (SeparationMode mode)
{
    switch (mode)
    {
        case SeparationMode::vocals: return gc::tr ("Vocals / Instrumental");
        case SeparationMode::band4: return gc::tr ("Standard band (4 stems)");
        case SeparationMode::band6: return gc::tr ("Extended band (6 stems)");
    }
    return {};
}

juce::String displayName (QualityTier tier)
{
    switch (tier)
    {
        case QualityTier::fast: return gc::tr ("Fast");
        case QualityTier::balanced: return gc::tr ("Balanced");
        case QualityTier::max: return gc::tr ("Maximum quality");
        case QualityTier::studio: return gc::tr ("Studio Quality");
    }
    return {};
}

juce::String displayName (PracticePreset preset)
{
    switch (preset)
    {
        case PracticePreset::originalMix: return gc::tr ("Original Mix");
        case PracticePreset::vocalsOnly: return gc::tr ("Vocals Only");
        case PracticePreset::guitarPractice: return gc::tr ("Guitar Practice (No Guitar)");
        case PracticePreset::rhythmSection: return gc::tr ("Rhythm Section");
        case PracticePreset::withoutVocals: return gc::tr ("No vocals");
        case PracticePreset::guitarSolo: return gc::tr ("Guitar Solo");
    }
    return {};
}
juce::String displayName (worker::SeparationStage stage, const std::string& device)
{
    switch (stage)
    {
        case worker::SeparationStage::downloadingModel: return gc::tr ("Downloading model…");
        case worker::SeparationStage::loadingModel: return gc::tr ("Loading model…");
        case worker::SeparationStage::separating:
            return juce::String (device).equalsIgnoreCase ("cpu") ? gc::tr ("Separating stems on the CPU…")
                                                                  : gc::tr ("Separating stems on the GPU…");
        case worker::SeparationStage::finalizing: return gc::tr ("Writing stems…");
    }
    return {};
}
} // namespace gc::gui
