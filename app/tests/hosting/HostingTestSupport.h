// Shared helpers for the hosting tests: the gc_test_plugin VST3, signal measurements.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <memory>
#include <stdexcept>

namespace gc::test
{
inline juce::File testPluginBundle() { return juce::File (GC_TEST_PLUGIN_VST3); }

/** The scanner helper executable (understands --gc-scan-plugin). */
inline juce::File pluginScanner() { return juce::File (GC_TEST_PLUGIN_SCANNER); }

inline juce::PluginDescription testPluginDescription()
{
    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile (found, testPluginBundle().getFullPathName());
    if (found.size() != 1)
        throw std::runtime_error ("gc_test_plugin not found");
    return *found[0];
}

/** An in-process instance of the "GC Test Gain" VST3 with its gain set (0…2). */
inline std::unique_ptr<juce::AudioPluginInstance> makeTestGainPlugin (float gain, double sampleRate = 48000,
                                                                     int blockSize = 512)
{
    juce::AudioPluginFormatManager formats;
    juce::addDefaultFormatsToManager (formats);
    juce::String error;
    auto instance = formats.createPluginInstance (testPluginDescription(), sampleRate, blockSize, error);
    if (instance == nullptr)
        throw std::runtime_error ("cannot create gc_test_plugin: " + error.toStdString());
    auto* parameter = instance->getParameters()[0];
    parameter->setValueNotifyingHost (gain / 2.0f);
    return instance;
}

/** Magnitude of `frequency` in `channel` over [start, end) (Goertzel), as an amplitude. */
inline double toneAmplitude (const juce::AudioBuffer<float>& b, int channel, double frequency, double sampleRate,
                             int start, int end)
{
    const auto* x = b.getReadPointer (channel);
    const auto w = 2 * juce::MathConstants<double>::pi * frequency / sampleRate;
    double s1 = 0, s2 = 0;
    for (int i = start; i < end; ++i)
    {
        const auto s = x[i] + 2 * std::cos (w) * s1 - s2;
        s2 = s1;
        s1 = s;
    }
    return 2 * std::sqrt (s1 * s1 + s2 * s2 - 2 * std::cos (w) * s1 * s2) / (end - start);
}

inline float sine (double frequency, float amplitude, juce::int64 frame, double sampleRate)
{
    return amplitude
           * static_cast<float> (std::sin (2 * juce::MathConstants<double>::pi * frequency
                                           * static_cast<double> (frame) / sampleRate));
}
} // namespace gc::test
