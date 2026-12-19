#include "gc/analysis/ChordEstimator.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace gc
{
namespace
{
/** A single frame, or a beat interval when a grid is available. */
struct Unit
{
    double start = 0;
    double end = 0;
    std::vector<float> chroma;
    int frameCount = 0;
    std::optional<int> bass;
    std::set<int> low;
};

const std::vector<Chord>& chords()
{
    static const auto all = Chord::all();
    return all;
}

size_t stateCount() { return chords().size() + 1; } // last state = no chord

size_t argmax (const std::vector<float>& values)
{
    return static_cast<size_t> (std::max_element (values.begin(), values.end()) - values.begin());
}

std::vector<Unit> analysisUnits (const Chromagram& chroma, double duration, const std::optional<std::vector<double>>& beatTimes)
{
    std::vector<Unit> units;
    std::vector<double> beats;
    if (beatTimes)
        for (double beat : *beatTimes)
            if (beat >= 0 && beat < duration)
                beats.push_back (beat);
    if (! beats.empty())
    {
        beats.push_back (duration);
        size_t index = 0;
        for (double end : beats)
        {
            const size_t first = index;
            std::vector<float> sum (12, 0.0f);
            while (index < chroma.times.size() && chroma.times[index] < end)
            {
                for (size_t i = 0; i < 12; ++i)
                    sum[i] += chroma.frames[index][i];
                ++index;
            }
            // A partial beat without a frame is missing evidence, not silence.
            if (index > first)
            {
                const auto noteCount = static_cast<int> (index - first);
                std::vector<int> votes (12, 0), support (12, 0);
                for (size_t f = first; f < index; ++f)
                {
                    if (chroma.bassNotes[f])
                        ++votes[static_cast<size_t> (*chroma.bassNotes[f])];
                    for (int note : chroma.lowNotes[f])
                        ++support[static_cast<size_t> (note)];
                }
                Unit unit;
                unit.start = units.empty() ? 0 : units.back().end;
                unit.end = end;
                unit.chroma = std::move (sum);
                unit.frameCount = noteCount;
                for (int pitch = 0; pitch < 12; ++pitch)
                    if (votes[static_cast<size_t> (pitch)] * 5 >= noteCount * 3)
                    {
                        unit.bass = pitch;
                        break;
                    }
                for (int pitch = 0; pitch < 12; ++pitch)
                    if (support[static_cast<size_t> (pitch)] * 2 >= noteCount)
                        unit.low.insert (pitch);
                units.push_back (std::move (unit));
            }
        }
    }
    else
    {
        const double half = chroma.hopSeconds / 2;
        for (size_t i = 0; i < chroma.times.size(); ++i)
        {
            const double t = chroma.times[i];
            units.push_back ({ std::max (0.0, t - half), std::min (duration, t + half), chroma.frames[i], 1,
                               chroma.bassNotes[i], chroma.lowNotes[i] });
        }
    }
    if (! units.empty())
    {
        units.front().start = 0;
        units.back().end = duration;
    }
    return units;
}

std::vector<std::vector<float>> emissionScores (const std::vector<Unit>& units)
{
    const auto states = stateCount();
    std::vector<float> energies;
    for (const auto& unit : units)
        energies.push_back (std::accumulate (unit.chroma.begin(), unit.chroma.end(), 0.0f) / static_cast<float> (unit.frameCount));
    const float loudest = energies.empty() ? 0 : *std::max_element (energies.begin(), energies.end());
    std::vector<std::vector<float>> emissions;

    for (size_t u = 0; u < units.size(); ++u)
    {
        const auto& unit = units[u];
        std::vector<float> e (states, 0.0f);
        const bool silent = loudest <= 0 || energies[u] < ChordEstimator::silenceRatio * loudest;
        if (silent)
        {
            e[states - 1] = 1;
        }
        else
        {
            // Compress doubled notes so a quieter third can still decide the quality.
            std::vector<float> pitches (12);
            for (size_t i = 0; i < 12; ++i)
                pitches[i] = std::sqrt (unit.chroma[i]);
            const float norm = std::sqrt (std::accumulate (unit.chroma.begin(), unit.chroma.end(), 0.0f));
            const float strongest = *std::max_element (pitches.begin(), pitches.end());
            for (size_t s = 0; s + 1 < states; ++s)
            {
                const auto& chord = chords()[s];
                const auto tones = chord.pitchClasses();
                float sum = 0, weakest = strongest;
                for (int note : tones)
                {
                    sum += pitches[static_cast<size_t> (note)];
                    weakest = std::min (weakest, pitches[static_cast<size_t> (note)]);
                }
                float score = norm > 0 ? sum / (norm * std::sqrt (static_cast<float> (tones.size()))) : 0;
                if (tones.size() == 4)
                {
                    // Require all four tones. Otherwise a triad plus a weak
                    // overtone can win merely by adding one more note.
                    // In maj7 and m7 the third's third harmonic also
                    // spells the seventh. Give those a higher threshold.
                    const bool likelyPartial = chord.quality() != Chord::Quality::dominantSeventh && ! unit.low.contains (tones[3]);
                    const float penalty = likelyPartial ? 0.06f : 0.025f;
                    score -= weakest < strongest * 0.4f ? 0.2f : penalty;
                }
                else if (chord.quality() == Chord::Quality::sus2 || chord.quality() == Chord::Quality::sus4)
                {
                    // Dsus2 and Asus4 share all their notes. Prefer the
                    // reading supported by the bass.
                    const float third = std::max (pitches[static_cast<size_t> ((chord.root() + 3) % 12)],
                                                  pitches[static_cast<size_t> ((chord.root() + 4) % 12)]);
                    score -= unit.bass == chord.root() ? 0.02f : 0.14f;
                    if (third > pitches[static_cast<size_t> (tones[1])] * 0.55f)
                        score -= 0.12f;
                }
                e[s] = score;
            }
            // Both a single pitch (0.58) and flat chroma (0.50) score below this.
            e[states - 1] = 0.68f;
        }
        // Accumulate one vote per frame, even when a beat pools several
        // frames. Otherwise the switch cost can swallow a one-beat chord.
        for (auto& value : e)
            value *= static_cast<float> (unit.frameCount);
        emissions.push_back (std::move (e));
    }
    return emissions;
}

std::vector<size_t> viterbi (const std::vector<std::vector<float>>& emissions)
{
    const auto states = stateCount();
    auto score = emissions[0];
    std::vector<std::vector<size_t>> back (emissions.size(), std::vector<size_t> (states, 0));
    for (size_t t = 1; t < emissions.size(); ++t)
    {
        const auto bestPrevious = argmax (score);
        std::vector<float> next (states, 0.0f);
        for (size_t s = 0; s < states; ++s)
        {
            const float stay = score[s], jump = score[bestPrevious] - ChordEstimator::switchPenalty;
            if (stay >= jump)
            {
                next[s] = stay + emissions[t][s];
                back[t][s] = s;
            }
            else
            {
                next[s] = jump + emissions[t][s];
                back[t][s] = bestPrevious;
            }
        }
        score = std::move (next);
    }
    std::vector<size_t> path (emissions.size(), 0);
    path.back() = argmax (score);
    for (size_t t = emissions.size() - 1; t > 0; --t)
        path[t - 1] = back[t][path[t]];
    return path;
}

std::vector<std::optional<Chord>> applyBass (const std::vector<size_t>& path, const std::vector<Unit>& units)
{
    // A held harmony can have several bass notes. Require a sustained
    // change before splitting a segment for a new slash symbol.
    const auto silence = stateCount() - 1;
    std::vector<std::optional<Chord>> symbols;
    for (auto state : path)
        symbols.push_back (state == silence ? std::nullopt : std::optional (chords()[state]));
    size_t start = 0;
    for (size_t end = 1; end <= units.size(); ++end)
    {
        if (! (end == units.size() || path[end] != path[start] || units[end].bass != units[start].bass))
            continue;
        if (const auto chord = symbols[start])
        {
            const double duration = units[end - 1].end - units[start].start;
            if (duration >= 0.3 && units[start].bass)
            {
                const Chord voicing (chord->root(), chord->quality(), units[start].bass);
                for (size_t i = start; i < end; ++i)
                    symbols[i] = voicing;
            }
            else if (duration < 0.3 && start > 0 && path[start - 1] == path[start])
            {
                // Hold the previous bass through a passing note or an
                // inconclusive frame at a transition.
                for (size_t i = start; i < end; ++i)
                    symbols[i] = symbols[start - 1];
            }
        }
        start = end;
    }
    return symbols;
}
} // namespace

std::vector<ChordSegment> ChordEstimator::estimate (std::span<const float> signal, double sampleRate,
                                                    const std::optional<std::vector<double>>& beatTimes)
{
    return estimate (Chromagram (signal, sampleRate), static_cast<double> (signal.size()) / sampleRate, beatTimes);
}

std::vector<ChordSegment> ChordEstimator::estimate (const Chromagram& chroma, double duration,
                                                    const std::optional<std::vector<double>>& beatTimes)
{
    const auto units = analysisUnits (chroma, duration, beatTimes);
    if (units.empty())
        return {};
    const auto emissions = emissionScores (units);
    const auto path = viterbi (emissions);
    const auto symbols = applyBass (path, units);

    // Merge runs into segments.
    std::vector<ChordSegment> segments;
    size_t runStart = 0;
    for (size_t t = 1; t <= units.size(); ++t)
    {
        if (! (t == units.size() || symbols[t] != symbols[runStart]))
            continue;
        const auto& chord = symbols[runStart];
        // Compare the decoded state with its strongest rival, including
        // silence. A clean seventh can only beat its triad by about 0.1.
        const auto state = path[runStart];
        const float scale = chord && chord->pitchClasses().size() == 4 ? 0.1f : 0.2f;
        double confidence = 0;
        if (chord)
        {
            for (size_t i = runStart; i < t; ++i)
            {
                const auto& scores = emissions[i];
                float rival = 0;
                bool hasRival = false;
                for (size_t s = 0; s < scores.size(); ++s)
                    if (s != state && (! hasRival || scores[s] > rival))
                    {
                        rival = scores[s];
                        hasRival = true;
                    }
                const float gap = (scores[state] - rival) / static_cast<float> (units[i].frameCount);
                confidence += static_cast<double> (std::min (1.0f, std::max (0.0f, gap / scale)));
            }
        }
        segments.push_back ({ units[runStart].start, units[t - 1].end, chord, confidence / static_cast<double> (t - runStart) });
        runStart = t;
    }
    return segments;
}
} // namespace gc
