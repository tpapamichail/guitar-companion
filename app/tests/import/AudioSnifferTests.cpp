// Port of AudioSnifferTests.swift.
#include <catch2/catch_test_macros.hpp>

#include "gc/import/AudioSniffer.h"
#include "support/AudioTestSupport.h"

#include <string_view>
#include <vector>

using gc::AudioContainer;
using gc::AudioSniffer;
using gc::test::fixture;

namespace
{
std::optional<AudioContainer> sniff (std::string_view bytes)
{
    return AudioSniffer::container (bytes.data(), bytes.size());
}

std::optional<AudioContainer> sniff (std::vector<unsigned char> bytes)
{
    return AudioSniffer::container (bytes.data(), bytes.size());
}

std::optional<AudioContainer> sniffWholeFile (const juce::File& file)
{
    juce::MemoryBlock data;
    REQUIRE (file.loadFileAsData (data));
    return AudioSniffer::container (data.getData(), data.getSize());
}
} // namespace

TEST_CASE ("AudioSniffer: recognises fixture containers", "[import][sniffer]")
{
    CHECK (sniffWholeFile (fixture ("tagged.m4a")) == AudioContainer::mpeg4);
    CHECK (sniffWholeFile (fixture ("plain.mp3")) == AudioContainer::mp3);
    CHECK (sniffWholeFile (fixture ("plain.flac")) == AudioContainer::flac);
    CHECK (sniffWholeFile (fixture ("plain.aac")) == AudioContainer::adts);
}

TEST_CASE ("AudioSniffer: recognises WAV, AIFF and raw streams", "[import][sniffer]")
{
    using namespace std::string_view_literals;
    CHECK (sniff ("RIFF\0\0\0\0WAVEfmt "sv) == AudioContainer::wav);
    CHECK (sniff ("FORM\0\0\0\0AIFFCOMM"sv) == AudioContainer::aiff);
    CHECK (sniff ("FORM\0\0\0\0AIFCCOMM"sv) == AudioContainer::aiff);
    CHECK (sniff ({ 0xFF, 0xFB, 0x90, 0x44 }) == AudioContainer::mp3); // MPEG-1 Layer III frame
    CHECK (sniff ({ 0xFF, 0xF1, 0x50, 0x80 }) == AudioContainer::adts); // AAC ADTS
}

TEST_CASE ("AudioSniffer: rejects random bytes", "[import][sniffer]")
{
    CHECK (sniffWholeFile (fixture ("corrupt.mp3")) == std::nullopt);
    CHECK (sniff (std::string_view {}) == std::nullopt);
    CHECK (sniff ("hello world") == std::nullopt);
}

TEST_CASE ("AudioSniffer: reads only the leading bytes of a file", "[import][sniffer]")
{
    CHECK (AudioSniffer::container (fixture ("tagged.m4a")) == AudioContainer::mpeg4);
    CHECK (AudioSniffer::container (fixture ("corrupt.mp3")) == std::nullopt);
    CHECK (AudioSniffer::container (fixture ("does-not-exist.wav")) == std::nullopt);
}
