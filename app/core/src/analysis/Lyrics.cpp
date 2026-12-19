#include "gc/analysis/Lyrics.h"

#include "gc/analysis/SongAnalysis.h"

#include <utf8proc.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>

GC_BEGIN_EXACT_FLOAT_COMPARE
namespace gc
{
namespace
{
struct CodePoint
{
    char32_t value = 0;
    std::size_t offset = 0;
    std::size_t length = 0;
};

/** Decodes UTF-8; an invalid byte becomes U+FFFD of length 1, so every byte
    of the input stays covered. */
std::vector<CodePoint> codePoints (std::string_view text)
{
    std::vector<CodePoint> points;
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
        points.push_back ({ static_cast<char32_t> (value), offset, static_cast<std::size_t> (length) });
        offset += static_cast<std::size_t> (length);
    }
    return points;
}

/** Swift `Character.isNewline`. */
bool isNewline (char32_t c)
{
    return (c >= 0x0A && c <= 0x0D) || c == 0x85 || c == 0x2028 || c == 0x2029;
}

/** `CharacterSet.whitespaces`: tab and the space separators (Zs). */
bool isSpace (char32_t c)
{
    return c == 0x09 || c == 0x20 || c == 0xA0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) || c == 0x202F
           || c == 0x205F || c == 0x3000;
}

/** Swift `Character.isWhitespace` (the Unicode White_Space property). */
bool isWhitespace (char32_t c)
{
    return isSpace (c) || isNewline (c);
}

template <typename Predicate>
std::string_view trim (std::string_view text, Predicate shouldTrim)
{
    const auto points = codePoints (text);
    std::size_t first = 0, last = points.size();
    while (first < last && shouldTrim (points[first].value))
        ++first;
    while (last > first && shouldTrim (points[last - 1].value))
        --last;
    if (first == last)
        return {};
    const auto begin = points[first].offset;
    return text.substr (begin, points[last - 1].offset + points[last - 1].length - begin);
}

/** Splits at every newline character; CR LF counts as one (a single Swift Character). */
std::vector<std::string_view> splitLines (std::string_view text)
{
    std::vector<std::string_view> lines;
    std::size_t start = 0;
    const auto points = codePoints (text);
    for (std::size_t i = 0; i < points.size(); ++i)
    {
        if (! isNewline (points[i].value))
            continue;
        lines.push_back (text.substr (start, points[i].offset - start));
        if (points[i].value == U'\r' && i + 1 < points.size() && points[i + 1].value == U'\n')
            ++i;
        start = points[i].offset + points[i].length;
    }
    lines.push_back (text.substr (start));
    return lines;
}

std::vector<std::string> splitWords (std::string_view text)
{
    std::vector<std::string> words;
    std::size_t start = std::string_view::npos;
    for (const auto& point : codePoints (text))
    {
        if (isWhitespace (point.value))
        {
            if (start != std::string_view::npos)
                words.emplace_back (text.substr (start, point.offset - start));
            start = std::string_view::npos;
        }
        else if (start == std::string_view::npos)
        {
            start = point.offset;
        }
    }
    if (start != std::string_view::npos)
        words.emplace_back (text.substr (start));
    return words;
}

bool isDigit (char c) { return c >= '0' && c <= '9'; }

bool isLetter (char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

std::string lowercased (std::string_view text)
{
    std::string result (text);
    for (auto& c : result)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char> (c - 'A' + 'a');
    return result;
}

/** Swift `Int(String)`: optional sign, ASCII digits only, nil on overflow. */
std::optional<int> parseInt (std::string_view text)
{
    bool negative = false;
    if (! text.empty() && (text.front() == '+' || text.front() == '-'))
    {
        negative = text.front() == '-';
        text.remove_prefix (1);
    }
    if (text.empty())
        return std::nullopt;
    std::int64_t value = 0;
    for (const auto c : text)
    {
        if (! isDigit (c))
            return std::nullopt;
        value = value * 10 + (c - '0');
        if (value > static_cast<std::int64_t> (std::numeric_limits<int>::max()) + 1)
            return std::nullopt;
    }
    value = negative ? -value : value;
    if (value > std::numeric_limits<int>::max() || value < std::numeric_limits<int>::min())
        return std::nullopt;
    return static_cast<int> (value);
}

/** Whole-line `[name:value]` with an ASCII letter name. */
std::optional<std::pair<std::string_view, std::string_view>> metadataTag (std::string_view line)
{
    if (line.size() < 3 || line.front() != '[' || line.back() != ']')
        return std::nullopt;
    std::size_t i = 1;
    while (i < line.size() && isLetter (line[i]))
        ++i;
    if (i == 1 || i >= line.size() || line[i] != ':')
        return std::nullopt;
    const auto value = line.substr (i + 1, line.size() - i - 2);
    if (value.find (']') != std::string_view::npos)
        return std::nullopt;
    return std::pair { line.substr (1, i - 1), value };
}

/** Matches `[0-9]+:[0-5][0-9](\.[0-9]{1,3})?` (minutes limited to `maxMinuteDigits`)
    followed by `close` at `text[pos]`; returns milliseconds and the position after `close`. */
std::optional<std::pair<int, std::size_t>> timeStamp (std::string_view text, std::size_t pos, char close,
                                                     std::size_t maxMinuteDigits)
{
    const auto minutesStart = pos;
    while (pos < text.size() && isDigit (text[pos]))
        ++pos;
    const auto minuteDigits = pos - minutesStart;
    if (minuteDigits == 0 || minuteDigits > maxMinuteDigits)
        return std::nullopt;
    if (pos + 3 > text.size() || text[pos] != ':' || text[pos + 1] < '0' || text[pos + 1] > '5' || ! isDigit (text[pos + 2]))
        return std::nullopt;
    std::int64_t minutes = 0;
    for (auto i = minutesStart; i < minutesStart + minuteDigits; ++i)
        minutes = std::min<std::int64_t> (minutes * 10 + (text[i] - '0'), 1'000'000);
    const int seconds = (text[pos + 1] - '0') * 10 + (text[pos + 2] - '0');
    pos += 3;
    std::string fraction;
    if (pos < text.size() && text[pos] == '.')
    {
        const auto fractionStart = pos + 1;
        auto end = fractionStart;
        while (end < text.size() && isDigit (text[end]) && end - fractionStart < 3)
            ++end;
        if (end == fractionStart)
            return std::nullopt;
        fraction = std::string (text.substr (fractionStart, end - fractionStart));
        pos = end;
    }
    if (pos >= text.size() || text[pos] != close)
        return std::nullopt;
    fraction = (fraction + "000").substr (0, 3);
    const auto ms = minutes * 60'000 + seconds * 1000 + std::stoi (fraction);
    if (ms > std::numeric_limits<int>::max())
        return std::nullopt;
    return std::pair { static_cast<int> (ms), pos + 1 };
}

/** Removes enhanced (A2) word tags `<mm:ss.xx>`. */
std::string removingWordTags (std::string_view text)
{
    std::string result;
    std::size_t pos = 0;
    while (pos < text.size())
    {
        if (text[pos] == '<')
            if (const auto tag = timeStamp (text, pos + 1, '>', std::numeric_limits<std::size_t>::max()))
            {
                pos = tag->second;
                continue;
            }
        result += text[pos++];
    }
    return result;
}

const std::array<std::string_view, 10> metadataNames { "ar", "al", "ti", "au", "by", "length", "offset", "re", "tool", "ve" };

bool isMetadataName (std::string_view name)
{
    const auto lower = lowercased (name);
    return std::find (metadataNames.begin(), metadataNames.end(), lower) != metadataNames.end();
}
} // namespace

Lyrics::Lyrics (std::string_view source)
{
    int offset = 0;
    struct Timed
    {
        int ms;
        std::string text;
    };
    std::vector<Timed> timed;
    std::vector<std::string> plain;
    bool hasUntimedText = false;

    for (const auto raw : splitLines (trim (source, isWhitespace)))
    {
        auto line = trim (raw, [] (char32_t c) { return isSpace (c) || c == 0xFEFF; });
        if (const auto tag = metadataTag (line); tag && isMetadataName (tag->first))
        {
            if (lowercased (tag->first) == "offset")
                offset = parseInt (trim (tag->second, isSpace)).value_or (0);
            continue;
        }
        std::vector<int> lineStarts;
        while (! line.empty() && line.front() == '[')
        {
            const auto tag = timeStamp (line, 1, ']', 5);
            if (! tag)
                break;
            lineStarts.push_back (tag->first);
            line.remove_prefix (tag->second);
            std::size_t skip = 0;
            for (const auto& point : codePoints (line))
            {
                if (! isWhitespace (point.value))
                    break;
                skip = point.offset + point.length;
            }
            line.remove_prefix (skip);
        }
        if (lineStarts.empty())
        {
            if (! line.empty())
                hasUntimedText = true;
            plain.emplace_back (line);
        }
        else
        {
            auto text = removingWordTags (line);
            plain.push_back (text);
            for (const auto start : lineStarts)
                timed.push_back ({ start, text });
        }
    }

    if (timed.empty() || hasUntimedText)
    {
        if (hasUntimedText)
            for (auto& text : plain)
                rows.push_back ({ std::nullopt, std::move (text), {} });
        return;
    }

    // Positive LRC offsets advance the display. Coalesce simultaneous translations.
    std::stable_sort (timed.begin(), timed.end(), [] (const Timed& a, const Timed& b) { return a.ms < b.ms; });
    std::vector<Line> result;
    for (const auto& entry : timed)
    {
        const double time = std::max (0.0, static_cast<double> (entry.ms) - static_cast<double> (offset)) / 1000;
        auto text = entry.text;
        if (! result.empty() && result.back().start == time)
        {
            const auto previous = std::move (result.back().text);
            result.pop_back();
            if (text.empty())
                text = previous;
            else if (! previous.empty())
                text = previous + "\n" + text;
        }
        result.push_back ({ time, std::move (text), {} });
    }
    if (std::any_of (result.begin(), result.end(), [] (const Line& line) { return ! line.text.empty(); }))
        rows = std::move (result);
}

std::optional<std::size_t> Lyrics::index (const std::vector<Line>& rows, double time)
{
    std::size_t low = 0, high = rows.size();
    while (low < high)
    {
        const auto mid = (low + high) / 2;
        const auto& start = rows[mid].start;
        if (! start)
            return std::nullopt;
        if (*start <= time)
            low = mid + 1;
        else
            high = mid;
    }
    if (low == 0)
        return std::nullopt;
    return low - 1;
}

std::vector<Lyrics::Line> Lyrics::songbook (const std::vector<ChordSegment>& chords, double duration, int transpose) const
{
    if (! isSynced() || chords.empty())
        return rows;
    auto result = rows;
    if (const auto first = result.front().start; first && *first > 0)
        result.insert (result.begin(), Line { 0.0, {}, {} });
    std::size_t remaining = 0;
    for (std::size_t i = 0; i < result.size(); ++i)
    {
        if (! result[i].start)
            continue;
        const auto start = *result[i].start;
        const auto end = i + 1 < result.size() ? result[i + 1].start.value_or (duration) : duration;
        if (! (end > start))
            continue;
        std::vector<Word> lineWords;
        for (auto& text : splitWords (result[i].text))
            lineWords.push_back ({ std::move (text), {} });
        if (lineWords.empty())
            lineWords.push_back ({ "♪", {} });
        while (remaining < chords.size() && chords[remaining].end <= start)
            ++remaining;
        for (auto s = remaining; s < chords.size() && chords[s].start < end; ++s)
        {
            const auto& segment = chords[s];
            if (! segment.chord)
                continue;
            const auto fraction = std::max (0.0, segment.start - start) / (end - start);
            const auto index = std::min (lineWords.size() - 1,
                                         static_cast<std::size_t> (fraction * static_cast<double> (lineWords.size())));
            lineWords[index].chords.push_back ((isUncertain (segment) ? "≈" : "") + segment.chord->transposed (transpose).name());
        }
        result[i].words = std::move (lineWords);
    }
    return result;
}

std::string Lyrics::read (const juce::File& file)
{
    juce::FileInputStream stream (file);
    if (! stream.openedOk())
        throw LyricsReadError ("cannot open " + file.getFullPathName().toStdString());
    std::string data (maximumFileSize + 1, '\0');
    std::size_t count = 0;
    while (count < data.size())
    {
        const auto read = stream.read (data.data() + count, static_cast<int> (data.size() - count));
        if (read <= 0)
            break;
        count += static_cast<std::size_t> (read);
    }
    data.resize (count);
    if (count > maximumFileSize)
        throw LyricsReadError ("the lyrics file is larger than 1 MiB");
    if (! juce::CharPointer_UTF8::isValidString (data.data(), static_cast<int> (data.size())))
        throw LyricsReadError ("the lyrics file is not UTF-8 text");
    if (Lyrics (data).lines().empty())
        throw LyricsReadError ("the lyrics file has no lyrics");
    return data;
}
} // namespace gc
GC_END_EXACT_FLOAT_COMPARE
