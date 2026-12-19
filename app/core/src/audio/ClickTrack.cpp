#include "gc/audio/ClickTrack.h"

#include "gc/audio/AudioFileIO.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace gc::audio
{
namespace
{
    /** One click, in Float math like the Swift original. */
    std::vector<float> click (float frequency, float amplitude, double sampleRate)
    {
        const auto count = static_cast<int> (0.025 * sampleRate);
        std::vector<float> samples (static_cast<size_t> (std::max (count, 0)));
        for (int i = 0; i < count; ++i)
        {
            const auto t = static_cast<float> (i) / static_cast<float> (sampleRate);
            samples[static_cast<size_t> (i)] = amplitude * std::sin (2 * juce::MathConstants<float>::pi * frequency * t)
                                               * std::exp (-t * 160);
        }
        return samples;
    }
} // namespace

juce::AudioBuffer<float> ClickTrack::buffer (const std::vector<double>& beats, const std::set<int>& downbeats,
                                             const std::set<int>& groups, juce::int64 frames, double sampleRate)
{
    const auto length = static_cast<int> (std::max<juce::int64> (frames, 0));
    juce::AudioBuffer<float> result (2, std::max (length, 1));
    result.clear();
    result.setSize (2, length, true, true, true);
    const auto normal = click (1000, 0.45f, sampleRate);
    const auto group = click (1300, 0.52f, sampleRate);
    const auto accent = click (1600, 0.6f, sampleRate);
    for (size_t index = 0; index < beats.size(); ++index)
    {
        const auto start = std::llround (beats[index] * sampleRate);
        const auto i = static_cast<int> (index);
        const auto& sound = downbeats.contains (i) ? accent : groups.contains (i) ? group : normal;
        for (size_t k = 0; k < sound.size(); ++k)
        {
            const auto at = start + static_cast<long long> (k);
            if (at < 0 || at >= length)
                continue;
            for (int c = 0; c < 2; ++c)
                result.getWritePointer (c)[at] += sound[k];
        }
    }
    return result;
}

void ClickTrack::write (const juce::File& file, const std::vector<double>& beats, const std::set<int>& downbeats,
                        const std::set<int>& groups, juce::int64 frames, double sampleRate)
{
    auto writer = AudioFileIO::createWriter (file, WriterSpec::scratch(), sampleRate, 2);
    // Write in chunks to bound memory for long songs.
    constexpr juce::int64 chunk = juce::int64 { 1 } << 20;
    for (juce::int64 start = 0; start < frames; start += chunk)
    {
        const auto count = std::min (chunk, frames - start);
        const auto offset = static_cast<double> (start) / sampleRate;
        const auto end = offset + static_cast<double> (count) / sampleRate;
        std::vector<double> local;
        std::set<int> localDownbeats, localGroups;
        for (size_t index = 0; index < beats.size(); ++index)
        {
            if (beats[index] < offset - 0.05 || beats[index] >= end)
                continue;
            const auto i = static_cast<int> (index);
            const auto localIndex = static_cast<int> (local.size());
            if (downbeats.contains (i))
                localDownbeats.insert (localIndex);
            if (groups.contains (i))
                localGroups.insert (localIndex);
            local.push_back (beats[index] - offset);
        }
        const auto part = buffer (local, localDownbeats, localGroups, count, sampleRate);
        if (! writer->writeFromAudioSampleBuffer (part, 0, part.getNumSamples()))
            throw std::runtime_error ("cannot write the click track " + file.getFullPathName().toStdString());
    }
}
} // namespace gc::audio
