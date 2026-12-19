#include "gc/domain/MixerState.h"

#include <algorithm>
#include <utility>

namespace gc
{
MixerState::MixerState (const std::vector<StemKind>& stemKinds)
{
    for (auto kind : stemKinds)
        channels.emplace (kind, ChannelState());
}

std::vector<StemKind> MixerState::stems() const
{
    std::vector<StemKind> result;
    for (const auto& [kind, channel] : channels)
        result.push_back (kind);
    return result;
}

std::vector<StemKind> MixerState::practiceOrder() const
{
    auto ordered = stems();
    if (channels.count (StemKind::guitar) == 0)
        return ordered;
    ordered.erase (std::remove (ordered.begin(), ordered.end(), StemKind::guitar), ordered.end());
    ordered.insert (ordered.begin(), StemKind::guitar);
    return ordered;
}

ChannelState MixerState::operator[] (StemKind kind) const
{
    const auto found = channels.find (kind);
    return found != channels.end() ? found->second : ChannelState();
}

ChannelState& MixerState::operator[] (StemKind kind) { return channels[kind]; }

bool MixerState::hasSolo() const
{
    return std::any_of (channels.begin(), channels.end(), [] (const auto& entry) { return entry.second.isSoloed; });
}

bool MixerState::isRouted (StemKind kind) const
{
    const auto channel = std::as_const (*this)[kind];
    return ! channel.isMuted && (! hasSolo() || channel.isSoloed);
}

float MixerState::effectiveGain (StemKind kind) const
{
    return isRouted (kind) ? std::min (std::max (std::as_const (*this)[kind].volume, 0.0f), maxVolume) : 0.0f;
}
} // namespace gc
