#pragma once

#include "gc/support/Warnings.h"

#include "gc/support/Date.h"
#include "gc/support/Uuid.h"

#include <string>

GC_BEGIN_EXACT_FLOAT_COMPARE
namespace gc
{
/** A guitar recording stored as a song-length file aligned to the stems. */
struct Take
{
    Uuid id;
    std::string name;
    /** Relative to the song directory, e.g. "takes/<ID>.wav". */
    std::string fileName;
    Date date;
    /** Song time (s) covered by the recording. */
    double start = 0;
    double end = 0;
    /** Practice speed it was recorded at. */
    double rate = 1;
    float volume = 1;
    bool isMuted = false;

    /** Gain the player applies. */
    float effectiveVolume() const { return isMuted ? 0.0f : (volume > 0.0f ? volume : 0.0f); }

    friend bool operator== (const Take&, const Take&) = default;
};
} // namespace gc
GC_END_EXACT_FLOAT_COMPARE
