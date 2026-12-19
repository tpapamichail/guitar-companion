#include "gc/audio/Waveform.h"

#include "gc/audio/AudioFileIO.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <stdexcept>

namespace gc::audio
{
std::vector<float> Waveform::peaks (const juce::File& file, int bins) { return peaks (std::vector { file }, bins); }

std::vector<float> Waveform::peaks (const std::vector<juce::File>& files, int bins)
{
    if (bins <= 0 || files.empty())
        return {};
    std::vector<std::unique_ptr<juce::AudioFormatReader>> owned;
    std::vector<juce::AudioFormatReader*> readers;
    for (const auto& file : files)
    {
        auto reader = AudioFileIO::openReader (file);
        if (reader == nullptr)
            throw std::runtime_error ("cannot read audio from " + file.getFullPathName().toStdString());
        readers.push_back (reader.get());
        owned.push_back (std::move (reader));
    }
    return peaks (readers, bins);
}

std::vector<float> Waveform::peaks (const std::vector<juce::AudioFormatReader*>& readers, int bins)
{
    if (bins <= 0 || readers.empty())
        return {};
    juce::int64 length = readers.front()->lengthInSamples;
    for (const auto* reader : readers)
        length = std::min (length, reader->lengthInSamples);
    std::vector<float> result (static_cast<std::size_t> (bins), 0.0f);
    if (length <= 0)
        return result;

    juce::AudioBuffer<float> sum (1, chunkFrames);
    juce::AudioBuffer<float> buffer;
    for (juce::int64 position = 0; position < length;)
    {
        const auto frames = static_cast<int> (std::min<juce::int64> (chunkFrames, length - position));
        auto* out = sum.getWritePointer (0);
        std::fill (out, out + frames, 0.0f);
        for (auto* reader : readers)
        {
            const auto channels = static_cast<int> (std::max (1u, reader->numChannels));
            buffer.setSize (channels, frames, false, false, true);
            reader->read (&buffer, 0, frames, position, true, true);
            // mono fold-down: average of channels, then add to the sum
            const auto scale = 1.0f / static_cast<float> (channels);
            for (int ch = 0; ch < channels; ++ch)
            {
                const auto* in = buffer.getReadPointer (ch);
                for (int i = 0; i < frames; ++i)
                    out[i] += in[i] * scale;
            }
        }
        // Distribute this chunk's samples over the bins they belong to.
        for (int offset = 0; offset < frames;)
        {
            const auto absolute = position + offset;
            const auto bin = static_cast<int> (std::min<juce::int64> (absolute * bins / length, bins - 1));
            const auto binEnd = static_cast<juce::int64> (bin + 1) * length / bins;
            const auto count = static_cast<int> (std::min<juce::int64> (binEnd - absolute, frames - offset));
            float peak = 0.0f;
            for (int i = offset; i < offset + count; ++i)
                peak = std::max (peak, std::abs (out[i]));
            auto& slot = result[static_cast<std::size_t> (bin)];
            slot = std::max (slot, std::min (peak, 1.0f));
            offset += std::max (count, 1);
        }
        position += frames;
    }
    return result;
}
} // namespace gc::audio
