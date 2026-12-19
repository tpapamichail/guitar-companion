#pragma once

#include "gc/import/AudioSniffer.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace gc
{
class DecodeError : public std::runtime_error
{
public:
    enum class Kind
    {
        /** No decoder accepted the data. */
        unreadable,
        /** The OS has no decoder for this container and FFmpeg is not available. */
        decoderMissing
    };

    DecodeError (Kind k, const std::string& message) : std::runtime_error (message), kind (k) {}

    Kind kind;
};

struct DecoderOptions
{
    /** argv prefix that runs FFmpeg (the executable, plus e.g. an interpreter
        for a stand-in); empty when FFmpeg is not available. Found by the caller
        in fixed directories only, never via PATH (ARCHITECTURE decision 18). */
    std::vector<std::string> ffmpeg;
    /** Where FFmpeg's temporary WAV goes; the system temp folder when unset. */
    juce::File scratchDirectory;
    /** Use the OS decoder for M4A/AAC when there is one (macOS CoreAudio). */
    bool systemDecoders = true;
};

/** A reader over decoded audio. When FFmpeg decoded the file, the temporary
    WAV it wrote lives as long as this object. */
class DecodedAudio
{
public:
    DecodedAudio (std::unique_ptr<juce::AudioFormatReader> reader, juce::File scratchFile = {});
    ~DecodedAudio();
    DecodedAudio (DecodedAudio&&) noexcept;
    DecodedAudio& operator= (DecodedAudio&&) noexcept;

    juce::AudioFormatReader& reader() const { return *audioReader; }
    bool usedFFmpeg() const { return scratch != juce::File(); }

private:
    juce::File scratch;
    std::unique_ptr<juce::AudioFormatReader> audioReader;
};

/** Picks the decoder from the sniffed container, not the file extension
    (ARCHITECTURE decision 10; plan §1.3):
    WAV/AIFF/FLAC/MP3 with JUCE on every OS; M4A/AAC with CoreAudio on macOS,
    elsewhere (or when that fails) with FFmpeg into a temporary float WAV.
    The source file is only read. */
class AudioDecoders
{
public:
    static bool decodesNatively (AudioContainer container);

    /** @throws DecodeError */
    static DecodedAudio open (const juce::File& file, AudioContainer container, const DecoderOptions& options);
};
} // namespace gc
