#include "gc/analysis/BeatTracker.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace gc
{
namespace
{
/** Compare short overlapping windows. A smooth path through their
    autocorrelations resists half/double-tempo jumps during fills. */
std::optional<std::vector<double>> localPeriods (std::span<const float> envelope, double fps, int hop)
{
    const auto lowerLag = static_cast<int> (60 * fps / TempoEstimator::maxBPM);
    const auto upperLag = static_cast<int> (60 * fps / TempoEstimator::minBPM);
    const auto count = static_cast<size_t> (upperLag - lowerLag + 1);
    std::vector<double> periods (count), prior (count);
    for (size_t i = 0; i < count; ++i)
    {
        periods[i] = static_cast<double> (lowerLag) + static_cast<double> (i);
        prior[i] = std::exp (-0.5 * std::pow (std::log2 (60 * fps / periods[i] / 120), 2));
    }
    std::vector<double> scores (count, 0.0);
    std::vector<std::vector<int>> back;
    const auto size = static_cast<int> (envelope.size());
    const auto radius = static_cast<int> (3 * fps);
    for (int center = 0; center < size; center += hop)
    {
        const int from = std::max (0, center - radius), to = std::min (size, center + radius);
        const auto window = envelope.subspan (static_cast<size_t> (from), static_cast<size_t> (to - from));
        const auto r = TempoEstimator::autocorrelation (window, upperLag * 2);
        // Remove the baseline correlation of a nonnegative envelope.
        // Noise has high energy but no repeatable pulse.
        const float mean = std::accumulate (window.begin(), window.end(), 0.0f) / static_cast<float> (window.size());
        const float baseline = mean * mean;
        auto next = scores;
        std::vector<int> links (count);
        std::iota (links.begin(), links.end(), 0);
        for (size_t i = 0; i < count; ++i)
        {
            const auto lag = static_cast<size_t> (lowerLag) + i;
            for (size_t j = 0; j < count; ++j)
            {
                const double change = (periods[j] - periods[i]) / periods[i];
                const double value = scores[j] - 3 * change * change;
                if (value > next[i])
                {
                    next[i] = value;
                    links[i] = static_cast<int> (j);
                }
            }
            if (r[0] > baseline)
            {
                const float support = (r[lag] - baseline) + 0.5f * (r[2 * lag] - baseline);
                next[i] += prior[i] * static_cast<double> (support / (r[0] - baseline));
            }
        }
        scores = std::move (next);
        back.push_back (std::move (links));
    }
    if (back.empty())
        return std::nullopt;
    auto index = static_cast<int> (std::max_element (scores.begin(), scores.end()) - scores.begin());
    if (! (scores[static_cast<size_t> (index)] / static_cast<double> (back.size()) > 0.2))
        return std::nullopt;
    std::vector<double> result;
    for (auto links = back.rbegin(); links != back.rend(); ++links)
    {
        result.push_back (periods[static_cast<size_t> (index)]);
        index = (*links)[static_cast<size_t> (index)];
    }
    std::reverse (result.begin(), result.end());
    return result;
}
} // namespace

std::optional<TempoEstimate> BeatTracker::track (std::span<const float> envelope, double fps, double offset,
                                                 double duration)
{
    const auto size = static_cast<int> (envelope.size());
    std::vector<int> peaks;
    for (int i = 1; i + 1 < size; ++i)
        if (envelope[static_cast<size_t> (i)] > envelope[static_cast<size_t> (i - 1)]
            && envelope[static_cast<size_t> (i)] >= envelope[static_cast<size_t> (i + 1)])
            peaks.push_back (i);
    std::vector<float> strengths;
    for (int i : peaks)
        strengths.push_back (envelope[static_cast<size_t> (i)]);
    std::sort (strengths.begin(), strengths.end());
    if (strengths.size() < 6 || ! (strengths.back() > 0))
        return std::nullopt;
    // Limit the influence of an isolated loud crash or a quiet noise floor.
    const float reference = std::max (strengths.back() * 0.1f, strengths[strengths.size() * 9 / 10]);
    std::vector<double> evidence (envelope.size(), 0.0);
    for (int i : peaks)
        if (envelope[static_cast<size_t> (i)] >= reference * 0.12f)
            evidence[static_cast<size_t> (i)] = std::min (1.5, static_cast<double> (envelope[static_cast<size_t> (i)] / reference));

    const auto hop = static_cast<int> (std::round (2 * fps));
    const auto periods = localPeriods (envelope, fps, hop);
    if (! periods)
        return std::nullopt;
    std::vector<double> score (envelope.size(), 0.0);
    std::vector<int> previous (envelope.size(), -1);
    int end = 0;
    double endScore = 0;
    for (int i = 0; i < size; ++i)
    {
        const auto k = static_cast<size_t> (i / hop);
        const double fraction = static_cast<double> (i % hop) / hop;
        const double period = (*periods)[k] + fraction * ((*periods)[std::min (k + 1, periods->size() - 1)] - (*periods)[k]);
        // A zero-evidence frame can carry the pulse across a missing hit.
        // Quadratic timing cost distributes the gap over its missing beats.
        const auto minLag = static_cast<int> (period * 0.65), maxLag = static_cast<int> (period * 1.4);
        const double weight = 8 / (period * period);
        const auto si = static_cast<size_t> (i);
        if (i >= minLag)
        {
            for (int j = std::max (0, i - maxLag); j <= i - minLag; ++j)
            {
                const double delta = static_cast<double> (i - j) - period;
                const double candidate = score[static_cast<size_t> (j)] - weight * delta * delta;
                if (candidate > score[si])
                {
                    score[si] = candidate;
                    previous[si] = j;
                }
            }
        }
        score[si] += evidence[si];
        // Without a following beat to confirm a tempo change, favour
        // an on-time ending over a weak pickup in the final fill.
        if (! (evidence[si] > 0))
            continue;
        const double delta = previous[si] < 0 ? 0 : static_cast<double> (i - previous[si]) - period;
        const double terminal = score[si] - 2 * weight * delta * delta;
        if (terminal > endScore)
        {
            end = i;
            endScore = terminal;
        }
    }

    std::vector<double> path;
    int hits = 0;
    double strength = 0;
    while (end >= 0)
    {
        const auto e = static_cast<size_t> (end);
        path.push_back (static_cast<double> (end) / fps + offset);
        if (evidence[e] > 0)
        {
            ++hits;
            strength += static_cast<double> (envelope[e]);
        }
        end = previous[e];
    }
    if (hits < 6 || static_cast<size_t> (hits) * 2 < path.size() || static_cast<double> (hits) < duration * 0.5)
        return std::nullopt;
    std::reverse (path.begin(), path.end());

    // Extend across drum-free intros and tails at the nearest reliable tempo.
    constexpr size_t span = 4;
    const double firstPeriod = (path[span] - path[0]) / static_cast<double> (span);
    const double lastPeriod = (path.back() - path[path.size() - 1 - span]) / static_cast<double> (span);
    std::vector<double> beats;
    for (double time = path[0] - firstPeriod; time >= -0.015; time -= firstPeriod)
        beats.push_back (std::max (0.0, time));
    std::reverse (beats.begin(), beats.end());
    for (double time = path.back() + lastPeriod; time < duration - 0.015; time += lastPeriod)
        path.push_back (time);
    beats.insert (beats.end(), path.begin(), path.end());
    const double mean = static_cast<double> (std::accumulate (envelope.begin(), envelope.end(), 0.0f))
                        / static_cast<double> (envelope.size());
    const double contrast = std::max (0.0, 1 - mean / (strength / hits));
    const double confidence = contrast * hits / static_cast<double> (beats.size());
    if (! (confidence >= 0.3))
        return std::nullopt;
    const double bpm = 60 * static_cast<double> (beats.size() - 1) / (beats.back() - beats[0]);
    const double first = beats[0];
    return TempoEstimate { bpm, confidence, first, std::move (beats) };
}
} // namespace gc
