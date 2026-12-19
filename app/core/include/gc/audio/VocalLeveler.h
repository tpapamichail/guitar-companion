#pragma once

#include <juce_core/juce_core.h>

namespace gc::audio
{
/** Evens out loud and quiet vocal phrases by rendering a leveled copy of a vocals
    stem; the stem itself is never changed (ARCHITECTURE decision 30).

    Offline, so it can look ahead: the gain follows a phrase-length loudness estimate
    centred on each moment and never "pumps" after a loud note. Passages below the gate
    (pauses, breaths, bleed) are left at unity gain, so background noise is not brought
    up. */
class VocalLeveler
{
public:
    static constexpr double hop = 0.02;            ///< s between gain points
    static constexpr double loudnessWindow = 0.4;  ///< s of audio behind each loudness estimate
    static constexpr double gainSmoothing = 0.2;   ///< s moving average of the gain curve
    static constexpr double gateDB = -50.0;        ///< below this a passage is left alone
    static constexpr double maxBoostDB = 20.0;
    static constexpr double maxCutDB = 10.0;
    static constexpr float ceiling = 0.98f;        ///< peak limit of the result

    /** Writes the leveled copy of `input` to `output` (replaced) as a 32-bit float WAV
        with the input's rate, channels and length. Matches `LibraryManager::VocalRenderer`.
        @throws std::runtime_error when the input cannot be read or the output written. */
    static void render (const juce::File& input, const juce::File& output);
};
} // namespace gc::audio
