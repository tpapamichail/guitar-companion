#include "gc/audio/Limiter.h"

#include "gc/support/Warnings.h"

#include <algorithm>
#include <cmath>

GC_BEGIN_EXACT_FLOAT_COMPARE
namespace gc::audio
{
// Gain computer (per frame, channels linked):
//   required[k] = min(1, ceiling / peak[k])
//   held[k]     = min(required[k − L … k])            hold over L + 1 frames
//   release[k]  = held[k] when falling, else an exponential rise towards it
//   gain[k]     = mean(release[k − L + 1 … k])        box filter over L frames
// and the output is input[k − L] · gain[k]. Every value in the box window is at
// most the required gain of the frame leaving the delay line, so the output
// never exceeds the ceiling; the box filter makes the reduction a smooth ramp.

void Limiter::prepare (double sampleRate, int numChannels)
{
    channels = std::max (0, numChannels);
    lookahead = std::max (1, static_cast<int> (std::lround (lookaheadSeconds * sampleRate)));
    releaseCoefficient = static_cast<float> (std::exp (-1.0 / (releaseSeconds * sampleRate)));
    delay.assign (static_cast<size_t> (channels * lookahead), 0.0f);
    required.assign (static_cast<size_t> (lookahead + 1), 1.0f);
    envelope.assign (static_cast<size_t> (lookahead), 1.0f);
    reset();
}

void Limiter::reset() noexcept
{
    std::fill (delay.begin(), delay.end(), 0.0f);
    std::fill (required.begin(), required.end(), 1.0f);
    std::fill (envelope.begin(), envelope.end(), 1.0f);
    delayIndex = requiredIndex = envelopeIndex = 0;
    framesSinceReduction = lookahead + 1;
    unityRun = lookahead;
    release = 1.0f;
}

float Limiter::nextGain (float peak) noexcept
{
    const auto need = peak > ceiling ? ceiling / peak : 1.0f;
    required[static_cast<size_t> (requiredIndex)] = need;
    requiredIndex = (requiredIndex + 1) % (lookahead + 1);
    framesSinceReduction = need < 1.0f ? 0 : std::min (framesSinceReduction + 1, lookahead + 1);

    float held = 1.0f;
    if (framesSinceReduction <= lookahead)
        held = *std::min_element (required.begin(), required.end());

    if (held < release)
        release = held;
    else if (release < 1.0f)
    {
        release = held - (held - release) * releaseCoefficient;
        if (release > 0.9999f && held == 1.0f) // −0.001 dB: snap to exact unity
            release = 1.0f;
    }

    envelope[static_cast<size_t> (envelopeIndex)] = release;
    envelopeIndex = (envelopeIndex + 1) % lookahead;
    unityRun = release == 1.0f ? std::min (unityRun + 1, lookahead) : 0;
    if (unityRun >= lookahead)
        return 1.0f;

    float sum = 0.0f;
    for (const auto value : envelope)
        sum += value;
    return std::min (1.0f, sum / static_cast<float> (lookahead));
}

void Limiter::process (float* const* data, int numChannels, int numFrames) noexcept
{
    const auto used = std::min (numChannels, channels);
    for (int i = 0; i < numFrames; ++i)
    {
        float peak = 0.0f;
        for (int c = 0; c < used; ++c)
            peak = std::max (peak, std::abs (data[c][i]));
        const auto gain = nextGain (peak);
        auto* slot = delay.data() + static_cast<size_t> (delayIndex * channels);
        for (int c = 0; c < used; ++c)
        {
            const auto delayed = slot[c];
            slot[c] = data[c][i];
            data[c][i] = gain == 1.0f ? delayed : delayed * gain;
        }
        delayIndex = (delayIndex + 1) % lookahead;
    }
}
} // namespace gc::audio
GC_END_EXACT_FLOAT_COMPARE
