#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

#include <memory>

namespace gc::audio
{
enum class FileType
{
    wav,
    flac
};

enum class SampleFormat
{
    int16,
    int24,
    float32
};

struct WriterSpec
{
    FileType type = FileType::wav;
    SampleFormat sampleFormat = SampleFormat::float32;

    /** 32-bit float WAV: intermediate files (replaces the Swift app's .caf scratch files). */
    static WriterSpec scratch() { return { FileType::wav, SampleFormat::float32 }; }
};

struct AudioData
{
    juce::AudioBuffer<float> buffer;
    double sampleRate = 0;
};

/** Reading and writing audio files (replaces AVAudioFile). */
class AudioFileIO
{
public:
    /** WAV, AIFF, FLAC and MP3 (JUCE's own decoder on every OS, never Windows
        Media), plus CoreAudio on macOS for M4A/AAC. */
    static std::unique_ptr<juce::AudioFormatManager> makeFormatManager();

    /** nullptr when no registered format can read the file. */
    static std::unique_ptr<juce::AudioFormatReader> openReader (const juce::File& file);

    /** Creates `file`, replacing an existing one.
        @throws std::invalid_argument for an impossible spec (float FLAC),
                std::runtime_error when the file cannot be created. */
    static std::unique_ptr<juce::AudioFormatWriter> createWriter (const juce::File& file, const WriterSpec& spec,
                                                                  double sampleRate, int channels);

    /** Writes the whole buffer. @throws like createWriter, or std::runtime_error on a write error. */
    static void write (const juce::File& file, const juce::AudioBuffer<float>& buffer, double sampleRate,
                       const WriterSpec& spec);

    /** @throws std::runtime_error when the file cannot be read. */
    static AudioData readAll (const juce::File& file);
};
} // namespace gc::audio
