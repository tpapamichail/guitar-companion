#pragma once

#include "gc/audio/AudioFileIO.h"

#include <juce_core/juce_core.h>

namespace gc
{
/** The player's speed and pitch ranges (Swift `MultitrackPlayerLimits`). An export
    clamps to these so it sounds like what was practised. */
struct MultitrackPlayerLimits
{
    static constexpr float minRate = 0.5f, maxRate = 1.5f;
    static constexpr float minPitch = -12.0f, maxPitch = 12.0f;
};

/** Offline speed / pitch processing with the same stretcher the player uses
    (Signalsmith Stretch via `audio::Stretcher`, plan §2.1). */
class TimePitchRenderer
{
public:
    /** Renders `source` into `destination` (replaced) at `rate` (clamped to 0.25…4) and
        `pitchSemitones` (clamped to ±24), aligned with the input and round(length / rate)
        frames long. Returns the output peak.
        @throws std::runtime_error when the source cannot be read or the destination written. */
    static float process (const juce::File& source, const juce::File& destination, float rate, float pitchSemitones,
                          const audio::WriterSpec& spec);
};
} // namespace gc
