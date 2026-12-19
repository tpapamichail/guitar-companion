#include "gc/audio/AudioFileIO.h"

#include <stdexcept>

namespace gc::audio
{
namespace
{
int bitsPerSample (SampleFormat format)
{
    switch (format)
    {
        case SampleFormat::int16: return 16;
        case SampleFormat::int24: return 24;
        case SampleFormat::float32: return 32;
    }
    return 32;
}

std::string pathOf (const juce::File& file) { return file.getFullPathName().toStdString(); }
} // namespace

std::unique_ptr<juce::AudioFormatManager> AudioFileIO::makeFormatManager()
{
    // Not registerBasicFormats(): on Windows it would also add Windows Media,
    // which claims ".mp3" too. One MP3 decoder on every OS keeps results equal.
    auto formats = std::make_unique<juce::AudioFormatManager>();
    formats->registerFormat (new juce::WavAudioFormat(), true);
    formats->registerFormat (new juce::AiffAudioFormat(), false);
    formats->registerFormat (new juce::FlacAudioFormat(), false);
    formats->registerFormat (new juce::MP3AudioFormat(), false);
#if JUCE_MAC
    formats->registerFormat (new juce::CoreAudioFormat(), false);
#endif
    return formats;
}

std::unique_ptr<juce::AudioFormatReader> AudioFileIO::openReader (const juce::File& file)
{
    if (! file.existsAsFile())
        return nullptr;
    return std::unique_ptr<juce::AudioFormatReader> (makeFormatManager()->createReaderFor (file));
}

std::unique_ptr<juce::AudioFormatWriter> AudioFileIO::createWriter (const juce::File& file, const WriterSpec& spec,
                                                                    double sampleRate, int channels)
{
    if (spec.type == FileType::flac && spec.sampleFormat == SampleFormat::float32)
        throw std::invalid_argument ("FLAC cannot store floating-point samples");

    auto output = file.createOutputStream();
    if (output == nullptr || ! output->openedOk())
        throw std::runtime_error ("cannot create " + pathOf (file));
    // FileOutputStream appends to an existing file: start from empty.
    if (! output->setPosition (0) || output->truncate().failed())
        throw std::runtime_error ("cannot replace " + pathOf (file));

    const auto options = juce::AudioFormatWriterOptions {}
                             .withSampleRate (sampleRate)
                             .withNumChannels (channels)
                             .withBitsPerSample (bitsPerSample (spec.sampleFormat))
                             .withSampleFormat (spec.sampleFormat == SampleFormat::float32
                                                    ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint
                                                    : juce::AudioFormatWriterOptions::SampleFormat::integral);
    std::unique_ptr<juce::OutputStream> stream = std::move (output);
    std::unique_ptr<juce::AudioFormatWriter> writer;
    if (spec.type == FileType::flac)
        writer = juce::FlacAudioFormat().createWriterFor (stream, options);
    else
        writer = juce::WavAudioFormat().createWriterFor (stream, options);
    if (writer == nullptr)
        throw std::runtime_error ("cannot write audio to " + pathOf (file));
    return writer;
}

void AudioFileIO::write (const juce::File& file, const juce::AudioBuffer<float>& buffer, double sampleRate,
                         const WriterSpec& spec)
{
    auto writer = createWriter (file, spec, sampleRate, buffer.getNumChannels());
    // The writer finalises the header when destroyed (FLAC has no flush()).
    if (! writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples()))
        throw std::runtime_error ("cannot write audio to " + pathOf (file));
}

AudioData AudioFileIO::readAll (const juce::File& file)
{
    const auto reader = openReader (file);
    if (reader == nullptr || reader->lengthInSamples > std::numeric_limits<int>::max())
        throw std::runtime_error ("cannot read audio from " + pathOf (file));
    AudioData data;
    data.sampleRate = reader->sampleRate;
    const auto frames = static_cast<int> (reader->lengthInSamples);
    data.buffer.setSize (static_cast<int> (reader->numChannels), frames);
    if (! reader->read (&data.buffer, 0, frames, 0, true, true))
        throw std::runtime_error ("cannot read audio from " + pathOf (file));
    return data;
}
} // namespace gc::audio
