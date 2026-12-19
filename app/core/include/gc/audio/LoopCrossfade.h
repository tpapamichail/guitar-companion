#pragma once

#include "gc/audio/Lane.h"
#include "gc/domain/LoopRegion.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <optional>

namespace gc::audio
{
/** An A–B loop in frames: playback runs [start, end) and wraps from end to start. */
struct LoopBounds
{
    juce::int64 start = 0, end = 0;

    /** The loop's frames (seconds × rate, rounded, clamped to 0…length), or nullopt
        when it covers no frame (MultitrackPlayer.startAll). */
    static std::optional<LoopBounds> make (const LoopRegion& loop, double sampleRate, juce::int64 length);

    friend bool operator== (const LoopBounds&, const LoopBounds&) = default;
};

/** The equal-power crossfade at the loop boundary (ARCHITECTURE decision 14).

    The last n frames of the loop are replaced by a "tail": the loop's end fading
    out (cos) while the n frames just before its start fade in (sin). Playback
    wraps from the tail straight into `start`, which continues the faded-in
    audio, so there is no discontinuity and the timing is unchanged. */
namespace loopCrossfade
{
    inline constexpr double seconds = 0.015;

    /** n = min(trunc(0.015 · rate), start, (end − start) / 4); 0 means no crossfade. */
    juce::int64 length (const LoopBounds& loop, double sampleRate);

    /** The lane's tail for the loop: numChannels() × n frames (allocates; message thread). */
    juce::AudioBuffer<float> makeTail (const LaneSource& source, const LoopBounds& loop, juce::int64 n);
} // namespace loopCrossfade
} // namespace gc::audio
