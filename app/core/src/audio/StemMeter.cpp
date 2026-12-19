#include "gc/audio/StemMeter.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace gc::audio
{
void StemMeter::measure (const float* const* channels, int numChannels, int numFrames) noexcept
{
    float maximum = 0.0f;
    for (int c = 0; c < numChannels; ++c)
        for (int i = 0; i < numFrames; ++i)
            maximum = std::max (maximum, std::abs (channels[c][i]));
    storePeak (maximum);
}

void StemMeter::storePeak (float peak) noexcept { peakBits.store (std::bit_cast<std::uint32_t> (peak), std::memory_order_relaxed); }

float StemMeter::level (float gain) const noexcept
{
    const auto amplitude = std::bit_cast<float> (peakBits.load (std::memory_order_relaxed)) * gain;
    if (! (amplitude > 0.001f))
        return 0.0f;
    return std::min (1.0f, std::max (0.0f, 1.0f + std::log10 (amplitude) / 3.0f));
}
} // namespace gc::audio
