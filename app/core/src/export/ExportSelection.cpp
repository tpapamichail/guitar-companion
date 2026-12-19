#include "gc/export/ExportSelection.h"

#include <cmath>

namespace gc
{
MixerState ExportSelection::mixer (const MixerState& current) const
{
    auto state = current;
    switch (kind)
    {
        case Kind::currentMix:
            return current;
        case Kind::vocalsOnly:
            state.stabilizeBacking = false;
            for (auto stem : state.stems())
            {
                state[stem].isSoloed = false;
                state[stem].isMuted = stem != StemKind::vocals;
            }
            return state;
        case Kind::withoutVocals:
            for (auto stem : state.stems())
            {
                state[stem].isSoloed = false;
                state[stem].isMuted = stem == StemKind::vocals;
            }
            return state;
        case Kind::stem:
            return current.isolating (stemKind);
    }
    return state;
}

std::string ExportSelection::fileName (const std::string& song, ExportFormat format, float speed) const
{
    std::string suffix;
    switch (kind)
    {
        case Kind::currentMix: suffix = "Mix"; break;
        case Kind::vocalsOnly: suffix = "Vocals"; break;
        case Kind::withoutVocals: suffix = "Backing"; break;
        case Kind::stem: suffix = std::string (toString (stemKind)); break;
    }
    const auto percent = std::lround (speed * 100.0f); // Float math and .rounded() (half away from zero) as in Swift
    const auto tempo = speed < 1.0f || speed > 1.0f ? " (" + std::to_string (percent) + "%)" : std::string();
    return song + " - " + suffix + tempo + "." + std::string (fileExtension (format));
}
} // namespace gc
