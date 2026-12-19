#pragma once

#include <atomic>
#include <cstdint>

namespace gc::audio
{
/** Peak meter for one lane (port of StemMeter.swift). The render callback
    stores one peak per block; the UI reads it. Lock-free, never waits. */
class StemMeter
{
public:
    /** Stores the largest magnitude of the block over all channels (0 for an empty block). */
    void measure (const float* const* channels, int numChannels, int numFrames) noexcept;
    /** Stores an already measured peak. */
    void storePeak (float peak) noexcept;
    void reset() noexcept { storePeak (0.0f); }

    /** The last peak times `gain`, mapped from −60…0 dBFS onto 0…1. */
    float level (float gain) const noexcept;

private:
    std::atomic<std::uint32_t> peakBits { 0 };
};
} // namespace gc::audio
