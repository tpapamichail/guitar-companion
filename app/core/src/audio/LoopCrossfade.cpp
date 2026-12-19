#include "gc/audio/LoopCrossfade.h"

#include <algorithm>
#include <cmath>

namespace gc::audio
{
std::optional<LoopBounds> LoopBounds::make (const LoopRegion& loop, double sampleRate, juce::int64 length)
{
    const auto frame = [&] (double time)
    { return std::clamp<juce::int64> (static_cast<juce::int64> (std::llround (time * sampleRate)), 0, length); };
    const LoopBounds bounds { frame (loop.start()), frame (loop.end()) };
    if (bounds.end - bounds.start <= 0)
        return std::nullopt;
    return bounds;
}

juce::int64 loopCrossfade::length (const LoopBounds& loop, double sampleRate)
{
    const auto n = std::min ({ static_cast<juce::int64> (seconds * sampleRate), loop.start, (loop.end - loop.start) / 4 });
    return std::max<juce::int64> (0, n);
}

juce::AudioBuffer<float> loopCrossfade::makeTail (const LaneSource& source, const LoopBounds& loop, juce::int64 n)
{
    const auto frames = static_cast<int> (std::max<juce::int64> (0, n));
    const auto channels = source.numChannels();
    juce::AudioBuffer<float> outgoing (channels, frames), incoming (channels, frames);
    source.read (loop.end - frames, frames, outgoing.getArrayOfWritePointers(), 0);
    source.read (loop.start - frames, frames, incoming.getArrayOfWritePointers(), 0);
    for (int c = 0; c < channels; ++c)
    {
        auto* out = outgoing.getWritePointer (c);
        const auto* in = incoming.getReadPointer (c);
        for (int i = 0; i < frames; ++i)
        {
            const auto phase = juce::MathConstants<float>::halfPi * (static_cast<float> (i) + 0.5f) / static_cast<float> (frames);
            out[i] = out[i] * std::cos (phase) + in[i] * std::sin (phase);
        }
    }
    return outgoing;
}
} // namespace gc::audio
