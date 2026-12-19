// Port of SongInfoTests.swift (SongInfoTests + WebMetadataTests).
#include <catch2/catch_test_macros.hpp>

#include "SampleSong.h"
#include "gc/domain/SongInfo.h"

using gc::WebMetadata;

TEST_CASE ("SongInfo: edits trimmed title, artist and album", "[domain][songinfo]")
{
    const auto song = gc::withInfo (gc::test::sampleSong(), "  Wish You Were Here ", " Pink Floyd", "");
    CHECK (song.title == "Wish You Were Here");
    CHECK (song.artist == "Pink Floyd");
    CHECK (song.album == "");
}

TEST_CASE ("SongInfo: title cannot be empty", "[domain][songinfo]")
{
    CHECK_THROWS_AS (gc::withInfo (gc::test::sampleSong(), "   ", "A", ""), gc::SongInfoError);
    CHECK_THROWS_AS (gc::withInfo (gc::test::sampleSong(), "\n\t\xC2\xA0\xE3\x80\x80", "A", ""), gc::SongInfoError);
}

TEST_CASE ("SongInfo: trimming handles Unicode spaces and keeps inner text", "[domain][songinfo]")
{
    CHECK (gc::trimWhitespaceAndNewlines ("\xE2\x80\x83 Καλημέρα κόσμε\r\n\xC2\x85") == "Καλημέρα κόσμε");
    CHECK (gc::trimWhitespaceAndNewlines ("") == "");
    CHECK (gc::trimWhitespaceAndNewlines ("a") == "a");
}

TEST_CASE ("WebMetadata: prefers music fields", "[domain][webmetadata]")
{
    const WebMetadata m { "Some Upload Title", "Label VEVO", "Nirvana", "Lithium" };
    CHECK (m.suggestedTitle() == "Lithium");
    CHECK (m.suggestedArtist() == "Nirvana");
}

TEST_CASE ("WebMetadata: derives from the video title", "[domain][webmetadata]")
{
    const std::vector<std::array<std::string, 3>> cases {
        { "Radiohead - Creep (Official Music Video)", "Radiohead", "Creep" },
        { "Daft Punk – Get Lucky [Official Audio] (HD)", "Daft Punk", "Get Lucky" },
        { "Hotel California (Lyrics)", "Eagles - Topic", "Hotel California" },
        { "Live at Wembley", "SomeChannel", "Live at Wembley" },
    };
    for (const auto& [title, uploader, expected] : cases)
    {
        INFO (title);
        const WebMetadata m { title, uploader, std::nullopt, std::nullopt };
        CHECK (m.suggestedTitle() == expected);
    }
}

TEST_CASE ("WebMetadata: artist from title or uploader", "[domain][webmetadata]")
{
    const WebMetadata fromTitle { "Radiohead - Creep (Official Video)", "Radiohead", std::nullopt, std::nullopt };
    const WebMetadata fromUploader { "Hotel California", "Eagles - Topic", std::nullopt, std::nullopt };
    const WebMetadata none { "Hotel California", std::nullopt, std::nullopt, std::nullopt };
    CHECK (fromTitle.suggestedArtist() == "Radiohead");
    CHECK (fromUploader.suggestedArtist() == "Eagles");
    CHECK_FALSE (none.suggestedArtist().has_value());
}

TEST_CASE ("WebMetadata: parses the tool's JSON line", "[domain][webmetadata]")
{
    const auto m = WebMetadata::fromJsonLine (R"json({"title": "A - B (Official Video)", "uploader": "U", "artist": null, "track": null})json");
    REQUIRE (m.has_value());
    CHECK (m->title == "A - B (Official Video)");
    CHECK (m->uploader == "U");
    CHECK_FALSE (m->artist.has_value());
    CHECK_FALSE (WebMetadata::fromJsonLine ("/not/json").has_value());
    CHECK_FALSE (WebMetadata::fromJsonLine ("[1]").has_value());
    CHECK_FALSE (WebMetadata::fromJsonLine ("{broken").has_value());
    const auto trimmed = WebMetadata::fromJsonLine (R"json({"title": "  ", "track": " T ", "artist": 5})json");
    REQUIRE (trimmed.has_value());
    CHECK_FALSE (trimmed->title.has_value());
    CHECK (trimmed->track == "T");
    CHECK_FALSE (trimmed->artist.has_value());
}

TEST_CASE ("WebMetadata: decorations are only removed when they look like decorations", "[domain][webmetadata]")
{
    CHECK (WebMetadata::removingDecorations ("Song (Live)") == "Song (Live)");
    CHECK (WebMetadata::removingDecorations ("Song  (Remastered 2011)  [4K]") == "Song");
    const std::pair<std::string, std::string> expected { "A", "B" };
    CHECK (WebMetadata::split ("A — B") == expected);
    CHECK_FALSE (WebMetadata::split (" - B").has_value());
}
