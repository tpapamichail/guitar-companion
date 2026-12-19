#include "gc/audio/Lane.h"

#include "gc/audio/AudioFileIO.h"
#include "gc/audio/PlaybackEngine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace gc::audio
{
namespace
{
    /** A memory-mapped reader for WAV/AIFF, or nullptr for other formats. */
    std::unique_ptr<juce::MemoryMappedAudioFormatReader> mapFile (const juce::File& file)
    {
        juce::WavAudioFormat wav;
        juce::AiffAudioFormat aiff;
        for (juce::AudioFormat* format : std::array<juce::AudioFormat*, 2> { &wav, &aiff })
        {
            std::unique_ptr<juce::MemoryMappedAudioFormatReader> reader (format->createMemoryMappedReader (file));
            if (reader != nullptr && reader->numChannels > 0 && reader->lengthInSamples > 0 && reader->mapEntireFile()
                && reader->getMappedSection().getLength() == reader->lengthInSamples)
                return reader;
        }
        return nullptr;
    }
} // namespace

std::shared_ptr<const LaneSource> LaneSource::open (const juce::File& file)
{
    std::shared_ptr<LaneSource> source (new LaneSource());
    source->path = file;
    if (auto mapped = mapFile (file))
    {
        source->frames = mapped->lengthInSamples;
        source->rate = mapped->sampleRate;
        source->channels = std::min (2, static_cast<int> (mapped->numChannels));
        source->mapped = std::move (mapped);
        return source;
    }

    const auto reader = AudioFileIO::openReader (file);
    if (reader == nullptr || reader->numChannels == 0 || reader->sampleRate <= 0
        || reader->lengthInSamples > std::numeric_limits<int>::max())
        throw PlayerError (PlayerError::Kind::unreadable, "cannot read " + file.getFullPathName().toStdString());
    source->frames = reader->lengthInSamples;
    source->rate = reader->sampleRate;
    source->channels = std::min (2, static_cast<int> (reader->numChannels));
    source->decoded.setSize (source->channels, static_cast<int> (source->frames));
    if (! reader->read (source->decoded.getArrayOfWritePointers(), source->channels, 0, static_cast<int> (source->frames)))
        throw PlayerError (PlayerError::Kind::unreadable, "cannot read " + file.getFullPathName().toStdString());
    return source;
}

LaneSource::~LaneSource() = default;

void LaneSource::read (juce::int64 start, int numFrames, float* const* destination, int destinationOffset) const noexcept
{
    if (numFrames <= 0)
        return;
    // Silence outside the file; the rest is read in place.
    const auto first = std::clamp<juce::int64> (start, 0, frames);
    const auto last = std::clamp<juce::int64> (start + numFrames, 0, frames);
    const auto before = static_cast<int> (std::min<juce::int64> (first - start, numFrames));
    const auto inside = static_cast<int> (std::max<juce::int64> (0, last - first));
    const auto after = numFrames - before - inside;

    std::array<float*, 2> targets {};
    for (int c = 0; c < channels; ++c)
    {
        targets[static_cast<size_t> (c)] = destination[c] + destinationOffset + before;
        std::fill_n (destination[c] + destinationOffset, before, 0.0f);
        std::fill_n (destination[c] + destinationOffset + before + inside, after, 0.0f);
    }
    if (inside == 0)
        return;
    if (mapped != nullptr)
    {
        // The mapped reader converts in place without allocating or locking.
        if (! mapped->read (targets.data(), channels, first, inside))
            for (int c = 0; c < channels; ++c)
                std::fill_n (targets[static_cast<size_t> (c)], inside, 0.0f);
        return;
    }
    for (int c = 0; c < channels; ++c)
        std::copy_n (decoded.getReadPointer (c, static_cast<int> (first)), inside, targets[static_cast<size_t> (c)]);
}

PanGains PanGains::forPan (float pan, int numChannels) noexcept
{
    const auto p = std::clamp (pan, -1.0f, 1.0f);
    if (numChannels == 1)
    {
        const auto angle = (p + 1.0f) * juce::MathConstants<float>::pi / 4.0f;
        // Exact ends, like AVAudioMixerNode (cos(π/2) is not exactly 0 in float).
        if (p <= -1.0f)
            return { 1.0f, 0.0f };
        if (p >= 1.0f)
            return { 0.0f, 1.0f };
        return { std::cos (angle), std::sin (angle) };
    }
    return { p > 0.0f ? 1.0f - p : 1.0f, p < 0.0f ? 1.0f + p : 1.0f };
}
} // namespace gc::audio
