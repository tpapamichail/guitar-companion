#include "gc/audio/PlaybackEngineStretch.h"

#include "gc/export/TimePitchRenderer.h"

#include <algorithm>
#include <cmath>

namespace gc::audio::detail
{
StretchStage::StretchStage (double songRate, double deviceRate, int maxBlockFrames)
    : song (songRate),
      device (deviceRate),
      maxBlock (std::max (1, maxBlockFrames)),
      compensationSemitones (static_cast<float> (12.0 * std::log2 (songRate / deviceRate)))
{
    stretcher.prepare (2, songRate, maxBlock);
    inLatency = stretcher.inputLatency();
    outLatency = stretcher.outputLatency();
    // One device block at the highest speed, plus the slewed lead (PlaybackEngine
    // moves it by at most a quarter of a block) and rounding; or a whole pre-roll.
    const auto maxStep = static_cast<double> (MultitrackPlayerLimits::maxRate) * ratio();
    const auto block = static_cast<int> (std::ceil (maxBlock * maxStep * 1.25)) + 4;
    const auto preRoll = stretcher.outputSeekLength (maxStep) + 4;
    frames = std::max ({ maxBlock, block, preRoll });
    input.setSize (2, frames);
    lanes.setSize (2, frames);
}
} // namespace gc::audio::detail
