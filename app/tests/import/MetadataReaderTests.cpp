// New in the JUCE port: TagLib replaces AVURLAsset.commonMetadata
// (AudioImporter.readMetadata in Swift).
#include <catch2/catch_test_macros.hpp>

#include "gc/import/Artwork.h"
#include "gc/import/MetadataReader.h"
#include "support/AudioTestSupport.h"

using gc::MetadataReader;
using gc::test::fixture;

TEST_CASE ("MetadataReader: reads tags and artwork from M4A", "[import][metadata]")
{
    const auto metadata = MetadataReader::read (fixture ("tagged.m4a"));
    CHECK (metadata.title == "Fixture Title");
    CHECK (metadata.artist == "Fixture Artist");
    CHECK (metadata.album == "Fixture Album");
    REQUIRE (metadata.artwork.has_value());
    CHECK (gc::Artwork::imageExtension (*metadata.artwork) == "png");
}

TEST_CASE ("MetadataReader: trims values and drops empty ones (ID3)", "[import][metadata]")
{
    const auto metadata = MetadataReader::read (fixture ("tagged.mp3"));
    CHECK (metadata.title == "Padded Title");
    CHECK (metadata.artist == std::nullopt);
    CHECK (metadata.album == "MP3 Album");
    REQUIRE (metadata.artwork.has_value());
    CHECK (gc::Artwork::imageExtension (*metadata.artwork) == "jpg");
    CHECK (metadata.artwork->size() > 100);
}

TEST_CASE ("MetadataReader: untagged and unreadable files give empty metadata", "[import][metadata]")
{
    for (const auto* name : { "plain.mp3", "plain.flac", "corrupt.mp3", "does-not-exist.m4a" })
    {
        INFO (name);
        const auto metadata = MetadataReader::read (fixture (name));
        CHECK (metadata.title == std::nullopt);
        CHECK (metadata.artist == std::nullopt);
        CHECK (metadata.album == std::nullopt);
        CHECK (metadata.artwork == std::nullopt);
    }
}

TEST_CASE ("MetadataReader: non-ASCII paths are read", "[import][metadata]")
{
    gc::test::TempDirectory dir;
    const auto copy = dir.file().getChildFile (juce::CharPointer_UTF8 ("Τραγούδι \xc3\xbc.m4a"));
    REQUIRE (fixture ("tagged.m4a").copyFileTo (copy));
    CHECK (MetadataReader::read (copy).title == "Fixture Title");
}
