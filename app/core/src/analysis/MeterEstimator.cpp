#include "gc/analysis/MeterEstimator.h"

#include "gc/analysis/TempoEstimator.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace gc
{
namespace
{
struct Match
{
    Meter meter;
    int offset;
    int division;
    double score;
};

double correlation (const std::vector<double>& pattern, int offset, const std::vector<double>& folded, int count, double energy)
{
    const auto n = static_cast<int> (pattern.size());
    double dot = 0, sum = 0, squares = 0;
    for (int i = 0; i < n; ++i)
    {
        const double value = pattern[static_cast<size_t> ((i + n - offset) % n)];
        const auto repeats = static_cast<double> ((count + n - 1 - i) / n);
        dot += value * folded[static_cast<size_t> (i)];
        sum += value * repeats;
        squares += value * value * repeats;
    }
    return dot / std::sqrt (energy * (squares - sum * sum / count));
}

/** Compare short RMS windows around each onset to the preceding sustain.
    Scale stems independently so the mix level cannot decide the meter. */
std::vector<double> attacks (std::span<const float> signal, const std::vector<double>& times, double rate)
{
    const auto size = static_cast<int> (signal.size());
    const auto rms = [&] (double time)
    {
        const int start = std::max (0, static_cast<int> (time * rate));
        const int end = std::min (size, static_cast<int> ((time + 0.055) * rate));
        if (end <= start)
            return 0.0;
        float squares = 0;
        for (int i = start; i < end; ++i)
            squares += signal[static_cast<size_t> (i)] * signal[static_cast<size_t> (i)];
        const auto full = static_cast<double> (std::sqrt (squares / static_cast<float> (end - start)));
        // Block averages retain kick fundamentals and attenuate sharp
        // snare and hi-hat attacks. Keep broadband evidence for other drums.
        const int block = std::max (1, static_cast<int> (rate * 0.003));
        const int count = (end - start) / block;
        if (count <= 0)
            return full;
        double energy = 0;
        for (int i = 0; i < count; ++i)
        {
            const int from = start + i * block;
            float total = 0;
            for (int j = from; j < from + block; ++j)
                total += signal[static_cast<size_t> (j)];
            const auto low = static_cast<double> (total / static_cast<float> (block));
            energy += low * low;
        }
        return std::max (full, 3 * std::sqrt (energy / count));
    };
    std::vector<double> levels;
    levels.reserve (times.size());
    for (double time : times)
        levels.push_back (std::max (0.0, rms (time - 0.012) - rms (time - 0.075)));
    auto sorted = levels;
    std::sort (sorted.begin(), sorted.end());
    const double scale = std::max ({ sorted.back() * 0.25, sorted[sorted.size() * 95 / 100], 1e-6 });
    for (auto& level : levels)
        level = std::min (1.2, level / scale);
    return levels;
}
} // namespace

std::optional<MeterEstimate> MeterEstimator::estimate (const std::vector<double>& beats, std::span<const float> drums,
                                                       std::optional<std::span<const float>> bass, double sampleRate,
                                                       const std::vector<ChordSegment>& chords)
{
    if (beats.size() < 6 || ! (sampleRate > 0) || drums.empty())
        return std::nullopt;
    const double duration = static_cast<double> (drums.size()) / sampleRate;
    const double period = (beats.back() - beats.front()) / static_cast<double> (beats.size() - 1);
    std::vector<Match> matches;
    for (int division = 1; division <= 3; ++division)
    {
        if (! (period / division >= 0.12))
            continue;
        const auto times = subdivide (beats, division, duration);
        if (times.empty())
            continue;
        const auto count = static_cast<int> (times.size());
        const auto found = std::find (times.begin(), times.end(), beats.front());
        const int leading = found == times.end() ? 0 : static_cast<int> (found - times.begin());
        auto accents = attacks (drums, times, sampleRate);
        std::optional<std::vector<double>> low;
        if (bass)
            low = attacks (*bass, times, sampleRate);
        size_t chordIndex = 0;
        int innerHits = 0;
        for (int i = 0; i < count; ++i)
        {
            const auto si = static_cast<size_t> (i);
            if (low)
                accents[si] += 0.65 * (*low)[si];
            if ((i - leading) % division != 0 && accents[si] > 0.12)
                ++innerHits;
            // A harmonic change supports a downbeat, but the first chord
            // and rests do not identify the phase.
            while (chordIndex < chords.size() && chords[chordIndex].start < times[si] - 0.055)
                ++chordIndex;
            if (chordIndex > 0 && chordIndex < chords.size() && chords[chordIndex].chord
                && chords[chordIndex].start <= times[si] + 0.055)
                accents[si] += 0.3 * chords[chordIndex].confidence;
        }
        if (division > 1 && innerHits * 2 < count - static_cast<int> (beats.size()))
            continue;
        const double mean = std::accumulate (accents.begin(), accents.end(), 0.0) / count;
        std::vector<double> centered;
        double energy = 0;
        for (double accent : accents)
        {
            centered.push_back (accent - mean);
            energy += (accent - mean) * (accent - mean);
        }
        if (! (energy > 0.0025 * count))
            continue;
        for (auto meter : allMeters)
        {
            const int n = meterUnits (meter);
            if (count < 3 * n)
                continue;
            if (division > 1 && meterDenominator (meter) == 4 && period / division < 60 / TempoEstimator::maxBPM)
                continue;
            const auto secondary = meterGroupStarts (meter);
            std::vector<double> pattern;
            for (int u = 0; u < n; ++u)
                pattern.push_back (u == 0 ? 1.0 : secondary.contains (u) ? 0.5 : 0.0);
            // Fold only after centering. The denominator retains variation
            // across bars, so a single loud fill cannot create a strong match.
            std::vector<double> folded (static_cast<size_t> (n), 0.0);
            for (int i = 0; i < count; ++i)
                folded[static_cast<size_t> (i % n)] += centered[static_cast<size_t> (i)];
            // A smaller accent on beat three is common in four. Compare
            // both templates before deciding this is a two-beat cycle.
            std::vector<std::vector<double>> patterns { pattern };
            if (meter == Meter::fourFour)
                patterns.push_back ({ 1, 0, 0.55, 0 });
            for (int offset = 0; offset < n; ++offset)
            {
                double score = -std::numeric_limits<double>::infinity();
                for (const auto& candidate : patterns)
                    score = std::max (score, correlation (candidate, offset, folded, count, energy));
                // A slight strong/weak alternation alone is also compatible
                // with four. Do not assign a confident two-beat bar to it.
                if (meter == Meter::twoFour && (score < 0.85 || std::abs (folded[0] - folded[1]) * 2 < 0.3 * count))
                    continue;
                matches.push_back ({ meter, offset, division, score });
            }
        }
    }
    // Swift's sort is stable, so ties keep their generation order.
    std::stable_sort (matches.begin(), matches.end(), [] (const Match& a, const Match& b) { return a.score > b.score; });
    if (matches.empty() || ! (matches.front().score >= 0.4))
        return std::nullopt;
    const auto& top = matches.front();
    // A pulse alone can fit 2/4 as well as a dotted pulse fits 6/8.
    // For the same bar length, prefer a near-tied compound pattern that
    // also explains the measured attacks between pulses.
    auto best = top;
    double margin = top.score - (matches.size() > 1 ? matches[1].score : 0);
    if (top.division == 1)
    {
        const auto compound = std::find_if (matches.begin(), matches.end(), [&] (const Match& match)
                                            {
                                                const auto groups = meterGroups (match.meter);
                                                return match.division == 3 && match.score >= std::max (0.4, top.score - 0.001)
                                                       && static_cast<int> (groups.size()) == meterUnits (top.meter)
                                                       && std::all_of (groups.begin(), groups.end(), [] (int g) { return g == 3; });
                                            });
        if (compound != matches.end())
        {
            best = *compound;
            margin = 0;
        }
    }
    const double confidence = std::min (1.0, best.score * (0.4 + std::min (0.6, 4 * margin)));
    return MeterEstimate { best.meter, best.offset, best.division, confidence };
}

std::vector<double> MeterEstimator::subdivide (const std::vector<double>& beats, int division, double duration)
{
    if (division <= 1 || beats.size() <= 1)
        return beats;
    std::vector<double> times;
    times.reserve (beats.size() * static_cast<size_t> (division));
    const double firstStep = (beats[1] - beats[0]) / division;
    for (int k = division - 1; k >= 1; --k)
    {
        const double time = beats[0] - firstStep * k;
        if (time >= -0.015)
            times.push_back (std::max (0.0, time));
    }
    for (size_t i = 0; i < beats.size(); ++i)
    {
        const size_t j = std::min (i, beats.size() - 2);
        const double step = (beats[j + 1] - beats[j]) / division;
        for (int k = 0; k < division; ++k)
        {
            const double time = beats[i] + k * step;
            if (time < duration)
                times.push_back (time);
        }
    }
    return times;
}
} // namespace gc
