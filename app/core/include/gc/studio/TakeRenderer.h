#pragma once

#include "gc/studio/TakeError.h"

#include <juce_core/juce_core.h>

#include <cstdint>

namespace gc::studio
{
/** Song time range (s) a rendered take covers. */
struct SongRange
{
    double start = 0;
    double end = 0;
};

/** Converts a raw capture into a song-length file aligned to the stems
    (ARCHITECTURE decision 22): undo the practice speed (stretch by 1/rate) and
    transposition with gc::audio::Stretcher, mix to mono, resample to the stems'
    rate, place at `songStart`, pad with silence to `songFrames`. Written as a
    24-bit mono WAV to a hidden `.<name>.partial` file, then renamed. */
class TakeRenderer
{
public:
    /** @param songStart song time (s) of the first raw sample; may be negative (count-in).
        @param rate practice speed while recording.
        @param pitchSemitones practice transposition while recording.
        @throws TakeError (outsideSong, empty, conversionFailed), std::runtime_error on I/O errors. */
    static SongRange render (const juce::File& raw, double songStart, double rate, double pitchSemitones,
                             std::int64_t songFrames, double songSampleRate, const juce::File& destination);
};
} // namespace gc::studio
