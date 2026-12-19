#include "gc/analysis/AudioAnalyzer.h"

#include "gc/analysis/ChordEstimator.h"
#include "gc/analysis/Chromagram.h"
#include "gc/analysis/KeyEstimator.h"
#include "gc/analysis/MeterEstimator.h"
#include "gc/analysis/TempoEstimator.h"
#include "gc/audio/AudioFileIO.h"

#include <algorithm>
#include <stdexcept>

namespace gc
{
std::vector<StemKind> AudioAnalyzer::rhythmStems (const std::vector<StemKind>& stems)
{
    if (std::find (stems.begin(), stems.end(), StemKind::drums) != stems.end())
        return { StemKind::drums };
    std::vector<StemKind> withoutVocals;
    std::copy_if (stems.begin(), stems.end(), std::back_inserter (withoutVocals), [] (StemKind k) { return k != StemKind::vocals; });
    return withoutVocals.empty() ? stems : withoutVocals;
}

std::vector<StemKind> AudioAnalyzer::harmonyStems (const std::vector<StemKind>& stems)
{
    std::vector<StemKind> harmonic;
    std::copy_if (stems.begin(), stems.end(), std::back_inserter (harmonic),
                  [] (StemKind k) { return k != StemKind::drums && k != StemKind::vocals; });
    return harmonic.empty() ? stems : harmonic;
}

SongAnalysis AudioAnalyzer::analyze (const std::map<StemKind, juce::File>& stems, const std::string& stemsFolder)
{
    std::vector<StemKind> kinds;
    for (const auto& entry : stems)
        kinds.push_back (entry.first);
    const auto files = [&stems] (const std::vector<StemKind>& selection)
    {
        std::vector<juce::File> result;
        for (auto kind : selection)
            if (const auto found = stems.find (kind); found != stems.end())
                result.push_back (found->second);
        return result;
    };
    const auto rhythm = mono (files (rhythmStems (kinds)));
    const auto harmony = mono (files (harmonyStems (kinds)));
    const double sampleRate = rhythm.sampleRate;
    const auto tempo = TempoEstimator::estimate (rhythm.samples, sampleRate);
    const double duration = static_cast<double> (harmony.samples.size()) / sampleRate;
    const Chromagram chroma (harmony.samples, sampleRate);
    const auto key = KeyEstimator::estimate (chroma);
    std::optional<std::vector<double>> grid;
    if (tempo.confidence >= 0.3)
    {
        if (tempo.beats)
        {
            grid = tempo.beats;
        }
        else
        {
            // Swift's floating-point stride: start + i × step.
            grid.emplace();
            const double step = 60 / tempo.bpm;
            for (int i = 0;; ++i)
            {
                const double time = tempo.firstBeat + i * step;
                if (time >= duration)
                    break;
                grid->push_back (time);
            }
        }
    }
    const auto chords = ChordEstimator::estimate (chroma, duration, grid);

    SongAnalysis analysis;
    analysis.stemsFolder = stemsFolder;
    analysis.detectedBPM = tempo.bpm;
    analysis.bpmConfidence = tempo.confidence;
    analysis.detectedFirstBeat = tempo.firstBeat;
    if (key.confidence > 0)
        analysis.detectedKey = key.key;
    analysis.keyConfidence = key.confidence;
    analysis.chords = chords;
    analysis.detectedBeats = tempo.beats;
    if (grid)
    {
        std::optional<Mono> bass;
        if (const auto found = stems.find (StemKind::bass); found != stems.end())
            bass = mono ({ found->second });
        std::optional<std::span<const float>> bassSamples;
        if (bass)
            bassSamples = std::span<const float> (bass->samples);
        analysis.detectedMeter = MeterEstimator::estimate (*grid, rhythm.samples, bassSamples, sampleRate, chords);
        // Materialise the notated units once. Audio, visuals and corrections
        // use exactly these timestamps, even at the edges of a loop.
        if (const auto estimate = analysis.detectedMeter; estimate && estimate->division > 1)
        {
            const auto ticks = MeterEstimator::subdivide (*grid, estimate->division, duration);
            analysis.detectedFirstBeat = ticks.at (0);
            if (tempo.beats)
                analysis.detectedBeats = ticks;
            // A tracker locked to half notes in a simple meter. Display
            // the recovered quarter-note tempo, one click per pulse.
            if (meterDenominator (estimate->meter) == 4)
            {
                analysis.detectedBPM *= static_cast<double> (estimate->division);
                analysis.detectedMeter = MeterEstimate { estimate->meter, estimate->offset, 1, estimate->confidence };
            }
        }
    }
    return analysis;
}

AudioAnalyzer::Mono AudioAnalyzer::mono (const std::vector<juce::File>& files)
{
    Mono result;
    bool sized = false;
    constexpr int chunk = 65536;
    juce::AudioBuffer<float> buffer;
    for (const auto& file : files)
    {
        const auto reader = audio::AudioFileIO::openReader (file);
        if (reader == nullptr)
            throw std::runtime_error ("cannot read " + file.getFullPathName().toStdString());
        result.sampleRate = reader->sampleRate;
        const auto length = reader->lengthInSamples;
        if (! sized)
        {
            result.samples.assign (static_cast<size_t> (std::max<juce::int64> (0, length)), 0.0f);
            sized = true;
        }
        const auto channels = static_cast<int> (reader->numChannels);
        const float scale = 1.0f / static_cast<float> (std::max (1, channels));
        buffer.setSize (channels, chunk, false, false, true);
        juce::int64 position = 0;
        while (position < length)
        {
            const auto n = static_cast<int> (std::min<juce::int64> ({ chunk, length - position,
                                                                       static_cast<juce::int64> (result.samples.size()) - position }));
            if (n <= 0)
                break;
            if (! reader->read (&buffer, 0, n, position, true, true))
                throw std::runtime_error ("cannot read " + file.getFullPathName().toStdString());
            float* out = result.samples.data() + position;
            for (int ch = 0; ch < channels; ++ch)
            {
                const float* in = buffer.getReadPointer (ch);
                for (int i = 0; i < n; ++i)
                    out[i] += in[i] * scale;
            }
            position += n;
        }
    }
    return result;
}
} // namespace gc
