#pragma once

#include <cstdint>

namespace gc::studio
{
/** Where a recording lands in song time (ARCHITECTURE decision 22, in samples of
    the capture clock instead of host time; plan §3 #22):

        song time of the first captured sample = songTimeAtStart
            + (firstCaptureSample − inputLatency − outputLatency − userCorrection − startSample)
              / sampleRate × rate

    `startSample` is the capture-clock sample at which `songTimeAtStart` was
    read from the player; `rate` is the practice speed while recording. */
struct TakeAlignment
{
    /** Capture clock (device) sample rate. */
    double sampleRate = 48000;
    /** Capture-clock sample at which recording started. */
    std::int64_t startSample = 0;
    /** Song time (s) the player reported for `startSample`; negative during a count-in. */
    double songTimeAtStart = 0;
    /** Practice speed while recording. */
    double rate = 1;
    /** Device input latency (frames). */
    int inputLatencySamples = 0;
    /** Device output latency (frames), including the player's own delay. */
    int outputLatencySamples = 0;
    /** The user's latency correction (s), RigSettings::latencyNudgeMS / 1000. */
    double userCorrectionSeconds = 0;

    /** Song time (s) of the capture-clock sample `firstCaptureSample`. */
    double songStart (std::int64_t firstCaptureSample) const;
};
} // namespace gc::studio
