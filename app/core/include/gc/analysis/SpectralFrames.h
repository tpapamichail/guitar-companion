#pragma once

#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace gc
{
/** Hann-windowed magnitude spectra of successive frames (pffft real FFT).

    Port of SpectralFrames.swift. The magnitudes match vDSP's scaling there:
    vDSP_fft_zrip returns twice the DFT and the Swift code divides by the frame
    size, so every bin is `2·|X_k| / N`. Bin 0 keeps DC only (vDSP packs the
    Nyquist value into its imaginary part, which the Swift code clears).
*/
class SpectralFrames
{
public:
    /** @param frameSize a power of two of at least 32 (pffft's real-FFT minimum). */
    SpectralFrames (int frameSize, int hop, double sampleRate);
    ~SpectralFrames();

    SpectralFrames (const SpectralFrames&) = delete;
    SpectralFrames& operator= (const SpectralFrames&) = delete;

    int frameSize() const { return size; }
    int hop() const { return hopSize; }
    double sampleRate() const { return rate; }
    int binCount() const { return size / 2; }
    double frequency (int bin) const { return bin * rate / size; }
    /** Time of a frame's centre, in seconds. */
    double time (int frame) const { return (static_cast<double> (frame) * hopSize + size / 2.0) / rate; }
    int frameCount (size_t sampleCount) const;

    using FrameCallback = std::function<void (int frame, std::span<const float> magnitudes)>;
    /** Calls `body` with each frame's magnitudes (`binCount()` values). */
    void forEachFrame (std::span<const float> signal, const FrameCallback& body) const;

private:
    int size;
    int hopSize;
    double rate;
    std::vector<float> window;
    struct Fft;
    std::unique_ptr<Fft> fft;
};
} // namespace gc
