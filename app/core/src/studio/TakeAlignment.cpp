#include "gc/studio/TakeAlignment.h"

namespace gc::studio
{
double TakeAlignment::songStart (std::int64_t firstCaptureSample) const
{
    const auto elapsedFrames = static_cast<double> (firstCaptureSample - startSample) - inputLatencySamples
                               - outputLatencySamples - userCorrectionSeconds * sampleRate;
    return songTimeAtStart + elapsedFrames / sampleRate * rate;
}
} // namespace gc::studio
