#include "gc/domain/SongInfo.h"

#include <juce_core/juce_core.h>
#include <nlohmann/json.hpp>

#include <array>

namespace gc
{
namespace
{
    bool isWhitespace (char32_t c, bool includeNewlines)
    {
        // Unicode general category Zs plus tab (CharacterSet.whitespaces) …
        if (c == 0x09 || c == 0x20 || c == 0xA0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) || c == 0x202F
            || c == 0x205F || c == 0x3000)
            return true;
        // … plus newlines (CharacterSet.whitespacesAndNewlines).
        return includeNewlines && ((c >= 0x0A && c <= 0x0D) || c == 0x85 || c == 0x2028 || c == 0x2029);
    }

    bool isContinuationByte (unsigned char byte) { return (byte & 0xC0) == 0x80; }

    /** Decodes the code point starting at `i` and returns it with its byte length.
        Invalid bytes decode as themselves so they are never treated as white space. */
    std::pair<char32_t, std::size_t> decodeAt (std::string_view text, std::size_t i)
    {
        const auto lead = static_cast<unsigned char> (text[i]);
        const std::size_t length = lead < 0x80 ? 1 : (lead >> 5) == 0x6 ? 2 : (lead >> 4) == 0xE ? 3 : (lead >> 3) == 0x1E ? 4 : 1;
        if (length == 1 || i + length > text.size())
            return { lead, 1 };
        char32_t value = lead & (0x7F >> length);
        for (std::size_t k = 1; k < length; ++k)
        {
            const auto byte = static_cast<unsigned char> (text[i + k]);
            if (! isContinuationByte (byte))
                return { lead, 1 };
            value = (value << 6) | (byte & 0x3F);
        }
        return { value, length };
    }

    std::string trim (std::string_view text, bool includeNewlines)
    {
        std::size_t begin = 0;
        while (begin < text.size())
        {
            const auto [c, length] = decodeAt (text, begin);
            if (! isWhitespace (c, includeNewlines))
                break;
            begin += length;
        }
        std::size_t end = text.size();
        while (end > begin)
        {
            auto start = end - 1;
            while (start > begin && isContinuationByte (static_cast<unsigned char> (text[start])))
                --start;
            const auto [c, length] = decodeAt (text, start);
            if (start + length != end || ! isWhitespace (c, includeNewlines))
                break;
            end = start;
        }
        return std::string (text.substr (begin, end - begin));
    }

    std::optional<std::string> nonEmpty (std::string text)
    {
        return text.empty() ? std::nullopt : std::optional<std::string> (std::move (text));
    }

    std::string lowercased (std::string_view text)
    {
        return juce::String::fromUTF8 (text.data(), (int) text.size()).toLowerCase().toStdString();
    }

    std::string replacingAll (std::string text, std::string_view target, std::string_view replacement)
    {
        for (auto at = text.find (target); at != std::string::npos; at = text.find (target, at + replacement.size()))
            text.replace (at, target.size(), replacement);
        return text;
    }

    const std::array<std::string_view, 10> decorationWords { "official", "video", "audio", "lyric", "hd",
                                                             "4k",       "visualizer", "remaster", "mv", "clip" };
} // namespace

std::string trimWhitespaceAndNewlines (std::string_view text) { return trim (text, true); }

Song withInfo (const Song& song, std::string_view title, std::string_view artist, std::string_view album)
{
    auto trimmedTitle = trim (title, true);
    if (trimmedTitle.empty())
        throw SongInfoError (SongInfoError::Kind::emptyTitle);
    auto result = song;
    result.title = std::move (trimmedTitle);
    result.artist = trim (artist, true);
    result.album = trim (album, true);
    return result;
}

std::optional<WebMetadata> WebMetadata::fromJsonLine (std::string_view line)
{
    if (line.empty() || line.front() != '{')
        return std::nullopt;
    const auto object = nlohmann::json::parse (line.begin(), line.end(), nullptr, false);
    if (object.is_discarded() || ! object.is_object())
        return std::nullopt;
    const auto text = [&object] (const char* key) -> std::optional<std::string>
    {
        const auto found = object.find (key);
        if (found == object.end() || ! found->is_string())
            return std::nullopt;
        return nonEmpty (trim (found->get_ref<const std::string&>(), true));
    };
    return WebMetadata { text ("title"), text ("uploader"), text ("artist"), text ("track") };
}

std::optional<std::string> WebMetadata::suggestedTitle() const
{
    if (track)
        return track;
    if (! title)
        return std::nullopt;
    const auto cleaned = removingDecorations (*title);
    const auto parts = split (cleaned);
    return nonEmpty (parts ? parts->second : cleaned);
}

std::optional<std::string> WebMetadata::suggestedArtist() const
{
    if (artist)
        return artist;
    if (title)
        if (const auto parts = split (removingDecorations (*title)))
            return parts->first;
    if (! uploader)
        return std::nullopt;
    const auto withoutSuffixes = replacingAll (replacingAll (*uploader, " - Topic", ""), "VEVO", "");
    return nonEmpty (trim (withoutSuffixes, false));
}

std::string WebMetadata::removingDecorations (std::string_view title)
{
    std::string result (title);
    for (const auto& [open, close] : { std::pair<char, char> { '(', ')' }, std::pair<char, char> { '[', ']' } })
    {
        for (;;)
        {
            const auto start = result.rfind (open);
            if (start == std::string::npos)
                break;
            const auto end = result.find (close, start + 1);
            if (end == std::string::npos)
                break;
            const auto inside = lowercased (std::string_view (result).substr (start + 1, end - start - 1));
            bool decorated = false;
            for (auto word : decorationWords)
                decorated = decorated || inside.find (word) != std::string::npos;
            if (! decorated)
                break;
            result.erase (start, end + 1 - start);
        }
    }

    std::string joined;
    std::size_t at = 0;
    while (at < result.size())
    {
        const auto space = result.find (' ', at);
        const auto word = result.substr (at, space == std::string::npos ? std::string::npos : space - at);
        if (! word.empty())
            joined += (joined.empty() ? "" : " ") + word;
        if (space == std::string::npos)
            break;
        at = space + 1;
    }
    return joined;
}

std::optional<std::pair<std::string, std::string>> WebMetadata::split (std::string_view title)
{
    for (std::string_view separator : { " - ", " – ", " — " })
    {
        const auto at = title.find (separator);
        if (at == std::string_view::npos)
            continue;
        auto artistPart = trim (title.substr (0, at), false);
        auto namePart = trim (title.substr (at + separator.size()), false);
        if (! artistPart.empty() && ! namePart.empty())
            return std::pair { std::move (artistPart), std::move (namePart) };
    }
    return std::nullopt;
}
} // namespace gc
