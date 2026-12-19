#pragma once

#include <juce_core/juce_core.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace gc
{
struct AudioMetadata
{
    /** Trimmed; nullopt when missing or blank. */
    std::optional<std::string> title, artist, album;
    /** The first embedded picture's encoded bytes (PNG, JPEG, …). */
    std::optional<std::vector<std::uint8_t>> artwork;
};

/** Reads title, artist, album and artwork with TagLib (MP3, M4A, FLAC, WAV, AIFF).
    Never throws: unreadable files give empty metadata. Only reads the file. */
class MetadataReader
{
public:
    static AudioMetadata read (const juce::File& file);
};
} // namespace gc
