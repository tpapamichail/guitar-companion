#include "gc/analysis/Transcription.h"

#include <utf8proc.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string_view>

namespace gc
{
TranscriptionError::TranscriptionError (Kind kind)
    : std::runtime_error (kind == Kind::unavailable ? "transcription unavailable" : "no words transcribed"),
      errorKind (kind)
{
}

namespace
{
std::vector<utf8proc_int32_t> codePoints (std::string_view text)
{
    std::vector<utf8proc_int32_t> points;
    std::size_t offset = 0;
    while (offset < text.size())
    {
        utf8proc_int32_t value = 0;
        auto length = utf8proc_iterate (reinterpret_cast<const utf8proc_uint8_t*> (text.data() + offset),
                                        static_cast<utf8proc_ssize_t> (text.size() - offset), &value);
        if (length <= 0)
        {
            value = 0xFFFD;
            length = 1;
        }
        points.push_back (value);
        offset += static_cast<std::size_t> (length);
    }
    return points;
}

/** Swift `Character.isWhitespace` (the Unicode White_Space property). */
bool isWhitespace (utf8proc_int32_t c)
{
    return (c >= 0x09 && c <= 0x0D) || c == 0x20 || c == 0x85 || c == 0xA0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A)
           || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000;
}

std::string encode (utf8proc_int32_t c)
{
    utf8proc_uint8_t buffer[4];
    const auto length = utf8proc_encode_char (c, buffer);
    return std::string (reinterpret_cast<const char*> (buffer), static_cast<std::size_t> (length));
}

/** Whitespace-separated pieces joined by single spaces. */
std::string normalisedWord (std::string_view word)
{
    std::string result, piece;
    for (const auto c : codePoints (word))
    {
        if (! isWhitespace (c))
        {
            piece += encode (c);
            continue;
        }
        if (! piece.empty())
            result += (result.empty() ? "" : " ") + piece;
        piece.clear();
    }
    if (! piece.empty())
        result += (result.empty() ? "" : " ") + piece;
    return result;
}

/** Swift `String.count`: extended grapheme clusters. */
std::size_t characterCount (std::string_view text)
{
    const auto points = codePoints (text);
    if (points.empty())
        return 0;
    utf8proc_int32_t state = 0;
    std::size_t count = 1;
    for (std::size_t i = 1; i < points.size(); ++i)
        if (utf8proc_grapheme_break_stateful (points[i - 1], points[i], &state))
            ++count;
    return count;
}

bool endsSentence (std::string_view phrase)
{
    const auto points = codePoints (phrase);
    if (points.empty())
        return false;
    const auto last = points.back();
    for (const auto c : codePoints (".!?;。！？"))
        if (c == last)
            return true;
    return false;
}

std::string stamp (double time)
{
    const auto ms = static_cast<long long> (std::round (time * 1000));
    char buffer[32];
    std::snprintf (buffer, sizeof (buffer), "[%02lld:%02lld.%03lld]", ms / 60'000, ms / 1000 % 60, ms % 1000);
    return buffer;
}
} // namespace

std::string transcribedLyrics (const std::vector<TranscribedWord>& words, double duration)
{
    std::vector<std::string> lines;
    std::string phrase;
    double start = 0, end = 0;
    const auto flush = [&] (double next)
    {
        if (phrase.empty())
            return;
        lines.push_back (stamp (start) + phrase);
        if (next - end >= 2)
            lines.push_back (stamp (end));
        phrase.clear();
    };

    constexpr std::string_view punctuation = ",.!?;:";
    for (const auto& item : words)
    {
        const auto text = normalisedWord (item.word);
        if (text.empty() || ! (item.start >= start) || ! (item.start < duration) || ! (item.start < 6'000'000)
            || ! std::isfinite (item.end) || ! (item.end > item.start))
            continue;
        if (item.start - end >= 0.8 || item.start - start >= 5 || characterCount (phrase) + characterCount (text) > 42
            || endsSentence (phrase))
            flush (item.start);
        if (phrase.empty())
            start = item.start;
        else if (punctuation.find (text) == std::string_view::npos) // Swift `String.contains` (substring)
            phrase += " ";
        phrase += text;
        end = std::min (item.end, duration);
    }
    flush (duration);
    if (lines.empty())
        throw TranscriptionError (TranscriptionError::Kind::noWords);
    std::string result;
    for (const auto& line : lines)
        result += (result.empty() ? "" : "\n") + line;
    return result;
}
} // namespace gc
