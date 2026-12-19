#include "gc/studio/PitchDetector.h"

#include "gc/analysis/MusicTheory.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstddef>

namespace gc::studio
{
std::optional<DetectedPitch> PitchDetector::detect (const float* x, int count, double sampleRate)
{
    if (x == nullptr || count <= 0 || sampleRate <= 0)
        return std::nullopt;
    const auto tauMin = static_cast<int> (sampleRate / maxFrequency);
    const auto tauMax = static_cast<int> (sampleRate / minFrequency);
    const auto window = count - tauMax - 2;
    if (window < tauMax)
        return std::nullopt;

    double energy = 0;
    for (int i = 0; i < count; ++i)
        energy += static_cast<double> (x[i]) * x[i];
    if (std::sqrt (energy / count) <= 1e-4)
        return std::nullopt;

    // Difference function and its cumulative-mean normalisation.
    std::vector<double> d (static_cast<size_t> (tauMax + 2), 0.0);
    for (int tau = 1; tau <= tauMax + 1; ++tau)
    {
        double sum = 0;
        for (int i = 0; i < window; ++i)
        {
            const double diff = static_cast<double> (x[i + tau]) - x[i];
            sum += diff * diff;
        }
        d[static_cast<size_t> (tau)] = sum;
    }
    std::vector<double> normalised (static_cast<size_t> (tauMax + 2), 1.0);
    double running = 0;
    for (int tau = 1; tau <= tauMax + 1; ++tau)
    {
        const auto t = static_cast<size_t> (tau);
        running += d[t];
        normalised[t] = running > 0 ? d[t] * tau / running : 1.0;
    }

    // First dip under the threshold (then its local minimum), else the global minimum.
    int best = -1;
    for (int tau = tauMin; tau <= tauMax; ++tau)
    {
        if (normalised[static_cast<size_t> (tau)] < threshold)
        {
            while (tau + 1 <= tauMax && normalised[static_cast<size_t> (tau + 1)] < normalised[static_cast<size_t> (tau)])
                ++tau;
            best = tau;
            break;
        }
    }
    if (best < 0)
    {
        best = tauMin;
        for (int tau = tauMin + 1; tau <= tauMax; ++tau)
            if (normalised[static_cast<size_t> (tau)] < normalised[static_cast<size_t> (best)])
                best = tau;
    }
    const auto b = normalised[static_cast<size_t> (best)];
    if (b >= acceptance)
        return std::nullopt;

    // Parabolic interpolation for the sub-sample period.
    const auto a = normalised[static_cast<size_t> (best - 1)];
    const auto c = normalised[static_cast<size_t> (best + 1)];
    const auto denominator = a - 2 * b + c;
    const auto shift = std::abs (denominator) > 0 ? 0.5 * (a - c) / denominator : 0.0;
    const auto period = best + std::clamp (shift, -0.5, 0.5);
    return DetectedPitch { sampleRate / period, 1 - b };
}

double TunerReading::clampReference (double reference)
{
    return std::clamp (reference, minReference, maxReference);
}

TunerReading::TunerReading (double f, double r) : frequency (f), reference (r)
{
    const auto exact = 69 + 12 * std::log2 (frequency / reference);
    midiNote = static_cast<int> (std::lround (exact));
    cents = (exact - midiNote) * 100;
}

std::string TunerReading::noteName() const
{
    return PitchNames::name (midiNote);
}

int TunerReading::octave() const
{
    // Swift's integer division truncates toward zero, as C++'s does.
    return midiNote / 12 - 1;
}

int TunerReading::nearestStandardString() const
{
    static constexpr std::array<int, 6> strings { 64, 59, 55, 50, 45, 40 };
    const auto exact = 69 + 12 * std::log2 (frequency / reference);
    size_t best = 0;
    for (size_t i = 1; i < strings.size(); ++i)
        if (std::abs (strings[i] - exact) < std::abs (strings[best] - exact))
            best = i;
    return static_cast<int> (best) + 1;
}

TunerStream::TunerStream (double sampleRate, int w, int h)
    : rate (sampleRate), window (std::max (1, w)), hop (std::max (1, h)),
      ring (static_cast<size_t> (window), 0.0f), analysis (static_cast<size_t> (window), 0.0f)
{
}

std::vector<TunerStream::Update> TunerStream::feed (const float* samples, int count)
{
    std::vector<Update> updates;
    for (int i = 0; i < count; ++i)
    {
        ring[static_cast<size_t> (writeIndex)] = samples[i];
        writeIndex = (writeIndex + 1) % window;
        filled = std::min (filled + 1, window);
        ++sinceLast;
        if (filled == window && sinceLast >= hop)
        {
            sinceLast = 0;
            // Oldest sample first.
            const auto head = static_cast<size_t> (writeIndex);
            std::copy (ring.begin() + static_cast<std::ptrdiff_t> (head), ring.end(), analysis.begin());
            std::copy (ring.begin(), ring.begin() + static_cast<std::ptrdiff_t> (head),
                       analysis.begin() + static_cast<std::ptrdiff_t> (ring.size() - head));
            float peak = 0;
            for (const auto value : analysis)
                peak = std::max (peak, std::abs (value));
            updates.push_back ({ PitchDetector::detect (analysis.data(), window, rate), peak });
        }
    }
    return updates;
}
} // namespace gc::studio
