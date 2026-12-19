#pragma once

#include <juce_core/juce_core.h>

#include <cstddef>
#include <optional>

namespace gc
{
enum class AudioContainer
{
    wav,
    aiff,
    flac,
    mp3,
    mpeg4,
    adts
};

/** Identifies an audio container from its leading bytes. Decoders can be
    permissive (they "decode" random data as MPEG audio when they find a stray
    frame sync), so the importer requires a recognised signature first
    (ARCHITECTURE decision 10). */
class AudioSniffer
{
public:
    static std::optional<AudioContainer> container (const void* header, std::size_t size);
    /** Reads at most the first 12 bytes; nullopt when the file cannot be read. */
    static std::optional<AudioContainer> container (const juce::File& file);
};
} // namespace gc
