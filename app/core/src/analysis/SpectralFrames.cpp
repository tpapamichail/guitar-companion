#include "gc/analysis/SpectralFrames.h"

#include <pffft/pffft.h>

#include <cmath>
#include <numbers>
#include <stdexcept>

namespace gc
{
struct SpectralFrames::Fft
{
    explicit Fft (int n)
        : setup (pffft_new_setup (n, PFFFT_REAL)),
          input (static_cast<float*> (pffft_aligned_malloc (static_cast<size_t> (n) * sizeof (float)))),
          output (static_cast<float*> (pffft_aligned_malloc (static_cast<size_t> (n) * sizeof (float)))),
          work (static_cast<float*> (pffft_aligned_malloc (static_cast<size_t> (n) * sizeof (float))))
    {
        if (setup == nullptr || input == nullptr || output == nullptr || work == nullptr)
        {
            release();
            throw std::invalid_argument ("unsupported FFT size");
        }
    }

    ~Fft() { release(); }

    Fft (const Fft&) = delete;
    Fft& operator= (const Fft&) = delete;

    void release()
    {
        if (setup != nullptr)
            pffft_destroy_setup (setup);
        pffft_aligned_free (input);
        pffft_aligned_free (output);
        pffft_aligned_free (work);
        setup = nullptr;
        input = output = work = nullptr;
    }

    PFFFT_Setup* setup;
    float* input;
    float* output;
    float* work;
};

SpectralFrames::SpectralFrames (int frameSize, int hop, double sampleRate)
    : size (frameSize), hopSize (hop), rate (sampleRate)
{
    if (frameSize < 32 || (frameSize & (frameSize - 1)) != 0)
        throw std::invalid_argument ("frame size must be a power of two of at least 32");
    if (hop <= 0)
        throw std::invalid_argument ("hop must be positive");
    // vDSP's "denormalized" Hann window: 0.5·(1 − cos(2πn/N)), n = 0…N−1.
    window.resize (static_cast<size_t> (frameSize));
    for (int n = 0; n < frameSize; ++n)
        window[static_cast<size_t> (n)] = static_cast<float> (0.5 * (1 - std::cos (2 * std::numbers::pi * n / frameSize)));
    fft = std::make_unique<Fft> (frameSize);
}

SpectralFrames::~SpectralFrames() = default;

int SpectralFrames::frameCount (size_t sampleCount) const
{
    const auto frame = static_cast<size_t> (size);
    return sampleCount < frame ? 0 : static_cast<int> ((sampleCount - frame) / static_cast<size_t> (hopSize) + 1);
}

void SpectralFrames::forEachFrame (std::span<const float> signal, const FrameCallback& body) const
{
    const int half = size / 2;
    std::vector<float> magnitudes (static_cast<size_t> (half));
    // vDSP_fft_zrip yields 2·DFT and SpectralFrames.swift divides by N.
    const float scale = 2.0f / static_cast<float> (size);
    const int count = frameCount (signal.size());
    for (int index = 0; index < count; ++index)
    {
        const float* frame = signal.data() + static_cast<size_t> (index) * static_cast<size_t> (hopSize);
        for (int n = 0; n < size; ++n)
            fft->input[n] = frame[n] * window[static_cast<size_t> (n)];
        // Ordered real output: [DC, Nyquist, re1, im1, re2, im2, …].
        pffft_transform_ordered (fft->setup, fft->input, fft->output, fft->work, PFFFT_FORWARD);
        magnitudes[0] = std::abs (fft->output[0]) * scale; // keep DC only, as in Swift
        for (int k = 1; k < half; ++k)
        {
            const float re = fft->output[2 * k], im = fft->output[2 * k + 1];
            magnitudes[static_cast<size_t> (k)] = std::sqrt (re * re + im * im) * scale;
        }
        body (index, magnitudes);
    }
}
} // namespace gc
