#include "gc/audio/Stretcher.h"

#include <signalsmith-stretch/signalsmith-stretch.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace gc::audio
{
struct Stretcher::Engine
{
    explicit Engine (long seed) : stretch (seed) {}
    signalsmith::stretch::SignalsmithStretch<float> stretch;
};

Stretcher::Stretcher (long seed) : engine (std::make_unique<Engine> (seed)) {}
Stretcher::~Stretcher() = default;

void Stretcher::prepare (int channels, double sampleRate, int /*maxBlockFrames*/)
{
    // configure() sizes every internal buffer; process() only resizes within them.
    engine->stretch.presetDefault (channels, static_cast<float> (sampleRate));
    channelCount = channels;
}

void Stretcher::setTransposeSemitones (float semitones) { engine->stretch.setTransposeSemitones (semitones); }

void Stretcher::reset() { engine->stretch.reset(); }

int Stretcher::inputLatency() const { return engine->stretch.inputLatency(); }

int Stretcher::outputLatency() const { return engine->stretch.outputLatency(); }

int Stretcher::outputSeekLength (double rate) const
{
    return engine->stretch.outputSeekLength (static_cast<float> (rate));
}

void Stretcher::outputSeek (const float* const* inputs, int inputFrames) { engine->stretch.outputSeek (inputs, inputFrames); }

void Stretcher::process (const float* const* inputs, int inputFrames, float* const* outputs, int outputFrames)
{
    engine->stretch.process (inputs, inputFrames, outputs, outputFrames);
}

float Stretcher::processFile (const juce::File& source, const juce::File& destination, double rate, double semitones,
                              const WriterSpec& spec)
{
    const auto reader = AudioFileIO::openReader (source);
    if (reader == nullptr || reader->numChannels == 0 || reader->sampleRate <= 0)
        throw std::runtime_error ("cannot read audio from " + source.getFullPathName().toStdString());

    rate = std::clamp (rate, minOfflineRate, maxOfflineRate);
    semitones = std::clamp (semitones, -maxOfflineSemitones, maxOfflineSemitones);
    const auto channels = static_cast<int> (reader->numChannels);
    const auto inputLength = reader->lengthInSamples;
    const auto expected = static_cast<juce::int64> (std::llround (static_cast<double> (inputLength) / rate));

    Stretcher stretcher;
    stretcher.prepare (channels, reader->sampleRate, 0);
    stretcher.setTransposeSemitones (static_cast<float> (semitones));
    auto writer = AudioFileIO::createWriter (destination, spec, reader->sampleRate, channels);

    float peak = 0.0f;
    const auto write = [&] (const juce::AudioBuffer<float>& buffer, int frames)
    {
        if (frames <= 0)
            return;
        for (int c = 0; c < channels; ++c)
            peak = std::max (peak, buffer.getMagnitude (c, 0, frames));
        if (! writer->writeFromAudioSampleBuffer (buffer, 0, frames))
            throw std::runtime_error ("cannot write audio to " + destination.getFullPathName().toStdString());
    };

    // Same scheme as SignalsmithStretch::exact(), in chunks: pre-roll so output
    // frame 0 lines up with input frame 0, stream the rest, then flush the
    // tail. Reads past the end of the file return silence.
    const auto seekLength = stretcher.outputSeekLength (rate);
    juce::AudioBuffer<float> input (channels, std::max (seekLength, 1));
    reader->read (&input, 0, seekLength, 0, true, true);
    stretcher.outputSeek (input.getArrayOfReadPointers(), seekLength);

    const auto mainInput = std::max<juce::int64> (0, inputLength - seekLength);
    const auto tailOutput = std::min<juce::int64> (expected, std::llround (seekLength / rate));
    const auto mainOutput = mainInput > 0 ? expected - tailOutput : 0;

    constexpr int chunk = 4096;
    juce::AudioBuffer<float> output (channels, static_cast<int> (std::ceil (chunk / minOfflineRate)) + 2);
    juce::int64 consumed = 0, produced = 0;
    while (consumed < mainInput)
    {
        const auto inFrames = static_cast<int> (std::min<juce::int64> (chunk, mainInput - consumed));
        input.setSize (channels, inFrames, false, false, true);
        reader->read (&input, 0, inFrames, seekLength + consumed, true, true);
        consumed += inFrames;
        const auto target = static_cast<juce::int64> (
            std::llround (static_cast<double> (consumed) * static_cast<double> (mainOutput) / static_cast<double> (mainInput)));
        const auto outFrames = static_cast<int> (target - produced);
        output.setSize (channels, std::max (outFrames, 1), false, false, true);
        stretcher.process (input.getArrayOfReadPointers(), inFrames, output.getArrayOfWritePointers(), outFrames);
        write (output, outFrames);
        produced = target;
    }

    const auto remaining = static_cast<int> (expected - produced);
    if (remaining > 0)
    {
        output.setSize (channels, remaining, false, false, true);
        stretcher.engine->stretch.flush (output.getArrayOfWritePointers(), remaining, static_cast<float> (rate));
        write (output, remaining);
    }
    return peak;
}
} // namespace gc::audio
