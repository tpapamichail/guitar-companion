#pragma once

#include "gc/support/Warnings.h"

#include "gc/domain/StemKind.h"

#include <map>
#include <vector>

GC_BEGIN_EXACT_FLOAT_COMPARE
namespace gc
{
struct SavedMix;

struct ChannelState
{
    float volume = 1;
    float pan = 0;
    bool isMuted = false;
    bool isSoloed = false;

    friend bool operator== (const ChannelState&, const ChannelState&) = default;
};

/** Pure mixer model: volume, pan, mute and solo per stem.
    The audio engine applies `effectiveGain`; it never re-implements the rules. */
struct MixerState
{
    static constexpr float maxVolume = 2; // +6 dB headroom per stem

    std::map<StemKind, ChannelState> channels;
    float masterVolume = 1;
    /** Evens out loud and quiet vocal phrases during playback (the files are untouched). */
    bool vocalLeveling = false;
    /** Compensate for dips in the backing during singing, using the original vocal as a guide. */
    bool stabilizeBacking = false;

    MixerState() = default;
    explicit MixerState (const std::vector<StemKind>& stems);

    /** Stems in display order. */
    std::vector<StemKind> stems() const;
    /** Keep the guitar reachable even with only one strip above the fold. */
    std::vector<StemKind> practiceOrder() const;

    /** The channel, or a default channel for a stem the mixer does not have. */
    ChannelState operator[] (StemKind kind) const;
    /** Mutable access; like Swift's subscript setter it adds a missing stem. */
    ChannelState& operator[] (StemKind kind);

    bool hasSolo() const;
    /** Whether mute/solo let this stem through, regardless of its volume. */
    bool isRouted (StemKind kind) const;
    float effectiveGain (StemKind kind) const;

    /** This mixer with a saved mix applied; stems the mix does not know keep their defaults. */
    MixerState applying (const SavedMix& mix) const;
    /** Only `kind`, at unity gain: used to export single stems. */
    MixerState isolating (StemKind kind) const;

    friend bool operator== (const MixerState&, const MixerState&) = default;
};
} // namespace gc
GC_END_EXACT_FLOAT_COMPARE
