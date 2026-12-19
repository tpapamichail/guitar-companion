// Measurements used by the offline-processing and export tests (port of
// `audioLevelDB` and `audioPeak` from TestSupport.swift).
#pragma once

#include "support/AudioTestSupport.h"

#include <cmath>

namespace gc::test
{
/** dB RMS of channel 0 over [from, to) seconds. */
inline double audioLevelDB (const juce::File& file, double from, double to)
{
    const auto audio = readAll (file);
    const auto* x = audio.buffer.getReadPointer (0);
    const auto a = static_cast<int> (from * audio.sampleRate), b = static_cast<int> (to * audio.sampleRate);
    double sum = 0;
    for (int i = a; i < b; ++i)
        sum += static_cast<double> (x[i] * x[i]);
    return 10.0 * std::log10 (sum / static_cast<double> (b - a) + 1e-20);
}

inline float audioPeak (const juce::File& file) { return audioPeak (readAll (file).buffer); }

inline juce::MemoryBlock fileBytes (const juce::File& file)
{
    juce::MemoryBlock data;
    if (! file.loadFileAsData (data))
        throw std::runtime_error ("cannot read " + file.getFullPathName().toStdString());
    return data;
}

inline float sine (double amplitude, double frequency, juce::int64 frame, double sampleRate)
{
    return static_cast<float> (amplitude * std::sin (2.0 * juce::MathConstants<double>::pi * frequency
                                                     * static_cast<double> (frame) / sampleRate));
}
} // namespace gc::test
