#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

#include <vector>

namespace gc::audio
{
/** Peak envelope for waveform display: the maximum absolute sample of the summed
    inputs (each folded to mono) in each of `bins` equal time slices, clamped to 1. */
class Waveform
{
public:
    static constexpr int chunkFrames = 65536;

    /** @throws std::runtime_error when a file cannot be read. */
    static std::vector<float> peaks (const juce::File& file, int bins);
    /** Over the shortest file. @throws std::runtime_error when a file cannot be read. */
    static std::vector<float> peaks (const std::vector<juce::File>& files, int bins);
    /** For already opened readers (e.g. `DecodedAudio::reader()` for an M4A source). */
    static std::vector<float> peaks (const std::vector<juce::AudioFormatReader*>& readers, int bins);
};
} // namespace gc::audio
