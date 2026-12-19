#include "gc/analysis/KeyEstimator.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace gc
{
namespace
{
constexpr std::array<float, 12> majorProfile { 6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f };
constexpr std::array<float, 12> minorProfile { 6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f };

float pearson (const std::array<float, 12>& a, const std::array<float, 12>& b)
{
    const auto n = static_cast<float> (a.size());
    float sumA = 0, sumB = 0;
    for (size_t i = 0; i < a.size(); ++i)
    {
        sumA += a[i];
        sumB += b[i];
    }
    const float ma = sumA / n, mb = sumB / n;
    float num = 0, da = 0, db = 0;
    for (size_t i = 0; i < a.size(); ++i)
    {
        num += (a[i] - ma) * (b[i] - mb);
        da += (a[i] - ma) * (a[i] - ma);
        db += (b[i] - mb) * (b[i] - mb);
    }
    return da > 0 && db > 0 ? num / std::sqrt (da * db) : 0;
}
} // namespace

KeyEstimate KeyEstimator::estimate (std::span<const float> signal, double sampleRate)
{
    return estimate (Chromagram (signal, sampleRate));
}

KeyEstimate KeyEstimator::estimate (const Chromagram& chroma)
{
    std::array<float, 12> profile {};
    for (const auto& frame : chroma.frames)
        for (size_t i = 0; i < 12; ++i)
            profile[i] += frame[i];
    if (std::none_of (profile.begin(), profile.end(), [] (float v) { return v > 0; }))
        return { MusicalKey (0, false), 0 };
    const auto keys = MusicalKey::all();
    std::vector<float> scores;
    for (const auto& key : keys)
    {
        const auto& profileTemplate = key.isMinor ? minorProfile : majorProfile;
        std::array<float, 12> rotated {};
        for (int i = 0; i < 12; ++i)
            rotated[static_cast<size_t> (i)] = profileTemplate[static_cast<size_t> (((i - key.tonic) % 12 + 12) % 12)];
        scores.push_back (pearson (profile, rotated));
    }
    const auto best = static_cast<size_t> (std::max_element (scores.begin(), scores.end()) - scores.begin());
    // Softmax with a temperature that makes a 0.1 correlation margin decisive.
    double total = 0;
    for (float score : scores)
        total += std::exp (static_cast<double> (score - scores[best]) / 0.04);
    return { keys[best], 1 / total };
}
} // namespace gc
