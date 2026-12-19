#include "gc/analysis/TempoEstimator.h"

#include "gc/analysis/BeatTracker.h"
#include "gc/analysis/SpectralFrames.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace gc
{
TempoEstimate TempoEstimator::estimate (std::span<const float> signal, double sampleRate)
{
    const auto [envelope, fps, offset] = onsetEnvelope (signal, sampleRate);
    const TempoEstimate none { 120, 0, 0, std::nullopt };
    if (static_cast<double> (envelope.size()) <= std::trunc (fps * 4)
        || std::none_of (envelope.begin(), envelope.end(), [] (float v) { return v > 0; }))
        return none;

    if (auto tracked = BeatTracker::track (envelope, fps, offset, static_cast<double> (signal.size()) / sampleRate))
        return *tracked;

    // Coarse: autocorrelation with harmonic support and a tempo prior.
    const auto minLag = static_cast<int> (std::floor (60 / maxBPM * fps));
    const auto maxLag = static_cast<int> (std::ceil (60 / minBPM * fps));
    const auto r = autocorrelation (envelope, maxLag * 2);
    int bestLag = minLag;
    float bestScore = -std::numeric_limits<float>::infinity();
    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        const double bpm = 60 * fps / lag;
        const auto prior = static_cast<float> (std::exp (-0.5 * std::pow (std::log2 (bpm / 120) / 1.0, 2)));
        const float score = (r[static_cast<size_t> (lag)]
                             + 0.5f * r[static_cast<size_t> (std::min (2 * lag, static_cast<int> (r.size()) - 1))])
                            * prior;
        if (score > bestScore)
        {
            bestScore = score;
            bestLag = lag;
        }
    }

    // Fine: period ±3 % and phase, maximising the comb sum.
    double bestPeriod = bestLag, bestPhaseValue = 0;
    float bestComb = -std::numeric_limits<float>::infinity();
    for (double step = bestLag * 0.97; step <= bestLag * 1.03; step += 0.02)
    {
        const auto candidate = bestPhase (envelope, step);
        if (candidate.score > bestComb)
        {
            bestPeriod = step;
            bestPhaseValue = candidate.phase;
            bestComb = candidate.score;
        }
    }
    const auto comb = bestPhase (envelope, bestPeriod);
    const double confidence = comb.score > 0 ? static_cast<double> (std::max (0.0f, std::min (1.0f, 1 - comb.mean / comb.score)))
                                             : 0;

    const double bpm = 60 * fps / bestPeriod;
    const double period = 60 / bpm;
    double first = bestPhaseValue / fps + offset;
    first = std::fmod (first, period);
    if (first < 0)
        first += period;
    return { bpm, confidence, first, std::nullopt };
}

TempoEstimator::OnsetEnvelope TempoEstimator::onsetEnvelope (std::span<const float> signal, double sampleRate)
{
    const int frameSize = sampleRate > 30000 ? 1024 : 512;
    const int hop = std::max (1, static_cast<int> (std::round (sampleRate / 200)));
    const SpectralFrames frames (frameSize, hop, sampleRate);
    const auto bins = static_cast<size_t> (frames.binCount());
    std::vector<float> previous (bins, 0.0f), current (bins, 0.0f);
    std::vector<float> flux (static_cast<size_t> (frames.frameCount (signal.size())), 0.0f);
    frames.forEachFrame (signal, [&] (int index, std::span<const float> magnitudes)
                         {
                             for (size_t b = 0; b < bins; ++b)
                                 current[b] = std::log1p (1000 * magnitudes[b]);
                             if (index > 0)
                             {
                                 float sum = 0;
                                 for (size_t b = 0; b < bins; ++b)
                                     sum += std::max (0.0f, current[b] - previous[b]);
                                 flux[static_cast<size_t> (index)] = sum;
                             }
                             std::swap (previous, current);
                         });
    // Subtract a 0.4 s moving average and keep the positive part.
    const double fps = sampleRate / hop;
    const auto radius = static_cast<int> (0.2 * fps);
    const auto count = static_cast<int> (flux.size());
    std::vector<float> prefix (flux.size() + 1, 0.0f);
    for (size_t i = 0; i < flux.size(); ++i)
        prefix[i + 1] = prefix[i] + flux[i];
    std::vector<float> envelope (flux.size(), 0.0f);
    for (int i = 0; i < count; ++i)
    {
        const int lo = std::max (0, i - radius), hi = std::min (count, i + radius + 1);
        envelope[static_cast<size_t> (i)] = std::max (
            0.0f, flux[static_cast<size_t> (i)]
                      - (prefix[static_cast<size_t> (hi)] - prefix[static_cast<size_t> (lo)]) / static_cast<float> (hi - lo));
    }
    // Widen each onset (Gaussian, σ ≈ 10 ms) so integer lags and comb
    // positions do not miss narrow peaks between frames.
    const double sigma = 0.01 * fps;
    const auto kernelRadius = static_cast<int> (std::ceil (3 * sigma));
    std::vector<float> kernel;
    for (int k = -kernelRadius; k <= kernelRadius; ++k)
        kernel.push_back (static_cast<float> (std::exp (-0.5 * std::pow (k / sigma, 2))));
    std::vector<float> smoothed (envelope.size(), 0.0f);
    for (int i = 0; i < count; ++i)
    {
        if (! (envelope[static_cast<size_t> (i)] > 0))
            continue;
        for (size_t k = 0; k < kernel.size(); ++k)
        {
            const int j = i + static_cast<int> (k) - kernelRadius;
            if (j >= 0 && j < count)
                smoothed[static_cast<size_t> (j)] += envelope[static_cast<size_t> (i)] * kernel[k];
        }
    }
    return { std::move (smoothed), fps, frames.time (0) };
}

std::vector<float> TempoEstimator::autocorrelation (std::span<const float> x, int maxLag)
{
    const auto n = x.size();
    std::vector<float> r (static_cast<size_t> (maxLag) + 1, 0.0f);
    for (size_t lag = 0; lag < r.size(); ++lag)
    {
        if (lag >= n)
            continue;
        float dot = 0;
        for (size_t i = 0; i + lag < n; ++i)
            dot += x[i] * x[i + lag];
        r[lag] = dot / static_cast<float> (n - lag);
    }
    return r;
}

TempoEstimator::Phase TempoEstimator::bestPhase (std::span<const float> e, double period)
{
    double bestPhaseValue = 0;
    float bestScore = -std::numeric_limits<float>::infinity();
    float total = 0;
    const auto phases = static_cast<int> (std::ceil (period));
    const double last = static_cast<double> (e.size()) - 1;
    for (int p = 0; p < phases; ++p)
    {
        float sum = 0;
        int count = 0;
        for (double t = p; t < last; t += period)
        {
            const auto i = static_cast<size_t> (t);
            const auto f = static_cast<float> (t - static_cast<double> (i));
            sum += e[i] * (1 - f) + e[i + 1] * f;
            ++count;
        }
        const float value = count > 0 ? sum / static_cast<float> (count) : 0;
        total += value;
        if (value > bestScore)
        {
            bestScore = value;
            bestPhaseValue = p;
        }
    }
    return { bestPhaseValue, bestScore, total / static_cast<float> (std::max (phases, 1)) };
}
} // namespace gc
