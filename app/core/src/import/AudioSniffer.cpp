#include "gc/import/AudioSniffer.h"

#include <array>
#include <cstring>

namespace gc
{
std::optional<AudioContainer> AudioSniffer::container (const void* header, std::size_t size)
{
    const auto count = std::min<std::size_t> (size, 12);
    std::array<unsigned char, 12> b {};
    if (count > 0)
        std::memcpy (b.data(), header, count);

    const auto ascii = [&] (std::size_t from, const char* text)
    {
        const auto length = std::strlen (text);
        return count >= from + length && std::memcmp (b.data() + from, text, length) == 0;
    };

    if (ascii (0, "RIFF") && ascii (8, "WAVE"))
        return AudioContainer::wav;
    if (ascii (0, "FORM") && (ascii (8, "AIFF") || ascii (8, "AIFC")))
        return AudioContainer::aiff;
    if (ascii (0, "fLaC"))
        return AudioContainer::flac;
    if (ascii (4, "ftyp"))
        return AudioContainer::mpeg4;
    if (ascii (0, "ID3"))
        return AudioContainer::mp3;
    if (count < 2 || b[0] != 0xFF || (b[1] & 0xE0) != 0xE0)
        return std::nullopt;
    const auto layer = (b[1] >> 1) & 0x03;
    if (layer == 0)
        return (b[1] & 0xF6) == 0xF0 ? std::optional (AudioContainer::adts) : std::nullopt;
    return AudioContainer::mp3;
}

std::optional<AudioContainer> AudioSniffer::container (const juce::File& file)
{
    juce::FileInputStream stream (file);
    if (! stream.openedOk() || file.isDirectory())
        return std::nullopt;
    std::array<char, 12> header {};
    const auto read = stream.read (header.data(), static_cast<int> (header.size()));
    return container (header.data(), static_cast<std::size_t> (std::max (read, 0)));
}
} // namespace gc
