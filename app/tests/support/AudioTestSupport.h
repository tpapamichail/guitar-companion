// Audio test helpers (port of the audio parts of TestSupport.swift): temporary
// directories, fixtures, tone files and simple signal measurements. They use
// JUCE directly, not gc::audio, so they stay independent of the code under test.
#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <stdexcept>

namespace gc::test
{
/** A fresh, empty directory that is deleted (with its contents) on destruction. */
class TempDirectory
{
public:
    TempDirectory()
        : directory (juce::File::getSpecialLocation (juce::File::tempDirectory)
                         .getNonexistentChildFile ("gc-tests-", "", false))
    {
        if (! directory.createDirectory())
            throw std::runtime_error ("cannot create a temporary directory");
    }

    ~TempDirectory() { directory.deleteRecursively(); }

    TempDirectory (const TempDirectory&) = delete;
    TempDirectory& operator= (const TempDirectory&) = delete;

    const juce::File& file() const { return directory; }
    juce::File operator/ (const char* name) const { return directory.getChildFile (name); }

private:
    juce::File directory;
};

inline juce::File fixture (const char* name)
{
    return juce::File (GC_TEST_FIXTURES_DIR).getChildFile (name);
}

using SampleFunction = std::function<float (juce::int64 frame, double sampleRate)>;

/** A 440 Hz sine at 0.5 amplitude, like the Swift `writeTone` default. */
inline float defaultTone (juce::int64 frame, double sampleRate)
{
    return 0.5f * static_cast<float> (std::sin (2.0 * juce::MathConstants<double>::pi * 440.0
                                                 * static_cast<double> (frame) / sampleRate));
}

/** Writes a 32-bit float WAV with the same samples on every channel. */
inline void writeTone (const juce::File& file, double seconds, double sampleRate = 44100.0, int channels = 2,
                       const SampleFunction& sample = defaultTone)
{
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
    juce::WavAudioFormat wav;
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions {}
                                                   .withSampleRate (sampleRate)
                                                   .withNumChannels (channels)
                                                   .withBitsPerSample (32)
                                                   .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    if (writer == nullptr)
        throw std::runtime_error ("cannot write a tone file");
    const auto frames = static_cast<int> (std::llround (seconds * sampleRate));
    juce::AudioBuffer<float> buffer (channels, frames);
    for (int n = 0; n < frames; ++n)
    {
        const auto value = sample (n, sampleRate);
        for (int c = 0; c < channels; ++c)
            buffer.setSample (c, n, value);
    }
    if (! writer->writeFromAudioSampleBuffer (buffer, 0, frames))
        throw std::runtime_error ("cannot write a tone file");
}

struct LoadedAudio
{
    juce::AudioBuffer<float> buffer;
    double sampleRate = 0;
    unsigned int bitsPerSample = 0;
    bool usesFloatingPointData = false;
};

/** Reads a whole WAV/AIFF/FLAC file with JUCE's basic formats. */
inline LoadedAudio readAll (const juce::File& file)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
        throw std::runtime_error ("cannot read " + file.getFullPathName().toStdString());
    LoadedAudio result;
    result.sampleRate = reader->sampleRate;
    result.bitsPerSample = reader->bitsPerSample;
    result.usesFloatingPointData = reader->usesFloatingPointData;
    result.buffer.setSize (static_cast<int> (reader->numChannels), static_cast<int> (reader->lengthInSamples));
    reader->read (&result.buffer, 0, static_cast<int> (reader->lengthInSamples), 0, true, true);
    return result;
}

/** Rising zero crossings per second of channel 0 in [from, to). */
inline double zeroCrossingFrequency (const juce::AudioBuffer<float>& buffer, double sampleRate, int from, int to)
{
    const auto* x = buffer.getReadPointer (0);
    int crossings = 0;
    for (int i = from + 1; i < to; ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f)
            ++crossings;
    return crossings / (static_cast<double> (to - from) / sampleRate);
}

/** Largest absolute sample over all channels. */
inline float audioPeak (const juce::AudioBuffer<float>& buffer)
{
    float peak = 0.0f;
    for (int c = 0; c < buffer.getNumChannels(); ++c)
        peak = std::max (peak, buffer.getMagnitude (c, 0, buffer.getNumSamples()));
    return peak;
}
} // namespace gc::test
