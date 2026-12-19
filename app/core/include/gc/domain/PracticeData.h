#pragma once

#include "gc/support/Warnings.h"

#include "gc/domain/LoopRegion.h"
#include "gc/domain/MixerState.h"
#include "gc/support/Uuid.h"

#include <optional>
#include <string>

GC_BEGIN_EXACT_FLOAT_COMPARE
namespace gc
{
struct SavedLoop
{
    Uuid id;
    std::string name;
    LoopRegion region;

    static SavedLoop make (std::string name, LoopRegion region, Uuid id = Uuid::random());

    friend bool operator== (const SavedLoop&, const SavedLoop&) = default;
};

/** Per-song practice settings restored when the song is reopened. */
struct PracticeSettings
{
    float rate = 1;
    float pitchSemitones = 0;
    bool metronome = false;
    /** Bars counted in before playback (0 = off). */
    int countInBars = 0;
    float clickVolume = 0.8f;

    friend bool operator== (const PracticeSettings&, const PracticeSettings&) = default;
};

/** A named mixer setting the user saved for a song. */
struct SavedMix
{
    Uuid id;
    std::string name;
    std::map<StemKind, ChannelState> channels;
    float masterVolume = 1;
    // Older saved mixes lack these settings.
    std::optional<bool> stabilizeBacking;
    std::optional<bool> vocalLeveling;

    static SavedMix make (std::string name, const MixerState& mixer, Uuid id = Uuid::random());

    friend bool operator== (const SavedMix&, const SavedMix&) = default;
};
} // namespace gc
GC_END_EXACT_FLOAT_COMPARE
