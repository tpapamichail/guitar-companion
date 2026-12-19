#include "gc/domain/PracticeData.h"

namespace gc
{
SavedLoop SavedLoop::make (std::string name, LoopRegion region, Uuid id) { return { id, std::move (name), region }; }

SavedMix SavedMix::make (std::string name, const MixerState& mixer, Uuid id)
{
    return { id, std::move (name), mixer.channels, mixer.masterVolume, mixer.stabilizeBacking, mixer.vocalLeveling };
}

MixerState MixerState::applying (const SavedMix& mix) const
{
    MixerState result (stems());
    for (auto kind : stems())
    {
        const auto saved = mix.channels.find (kind);
        result[kind] = saved != mix.channels.end() ? saved->second : ChannelState();
    }
    result.masterVolume = mix.masterVolume;
    result.stabilizeBacking = mix.stabilizeBacking.value_or (false);
    result.vocalLeveling = mix.vocalLeveling.value_or (false);
    return result;
}

MixerState MixerState::isolating (StemKind kind) const
{
    MixerState result (stems());
    for (auto other : stems())
        if (other != kind)
            result[other].isMuted = true;
    return result;
}
} // namespace gc
