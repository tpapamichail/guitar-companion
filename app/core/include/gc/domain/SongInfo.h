#pragma once

#include "gc/support/Warnings.h"

#include "gc/domain/Song.h"

#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

GC_BEGIN_EXACT_FLOAT_COMPARE
namespace gc
{
struct SongInfoError : std::runtime_error
{
    enum class Kind
    {
        emptyTitle
    };

    explicit SongInfoError (Kind k) : std::runtime_error ("A song needs a title."), kind (k) {}
    Kind kind;
};

/** The song with edited, trimmed title, artist and album.
    @throws SongInfoError (emptyTitle) when the trimmed title is empty. */
Song withInfo (const Song& song, std::string_view title, std::string_view artist, std::string_view album);

/** Trims Unicode white space and newlines (Swift `.whitespacesAndNewlines`). */
std::string trimWhitespaceAndNewlines (std::string_view text);

/** What a web page says about its media, and the song title / artist it suggests. */
struct WebMetadata
{
    std::optional<std::string> title;
    std::optional<std::string> uploader;
    std::optional<std::string> artist;
    std::optional<std::string> track;

    /** Parses the JSON object yt-dlp prints for `%(.{title,uploader,artist,track})j`. */
    static std::optional<WebMetadata> fromJsonLine (std::string_view line);

    std::optional<std::string> suggestedTitle() const;
    std::optional<std::string> suggestedArtist() const;

    /** Drops "(Official Video)", "[HD]" and similar groups. */
    static std::string removingDecorations (std::string_view title);
    /** "Artist - Title" (hyphen, en or em dash) → (artist, title). */
    static std::optional<std::pair<std::string, std::string>> split (std::string_view title);

    friend bool operator== (const WebMetadata&, const WebMetadata&) = default;
};
} // namespace gc
GC_END_EXACT_FLOAT_COMPARE
