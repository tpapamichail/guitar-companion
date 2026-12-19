#include "gc/support/TextFold.h"

#include <utf8proc.h>

#include <cstdlib>
#include <vector>

namespace gc::text
{
namespace
{
const utf8proc_uint8_t* bytes (std::string_view text)
{
    return reinterpret_cast<const utf8proc_uint8_t*> (text.data());
}

struct CodePoint
{
    utf8proc_int32_t value;
    std::size_t offset; // byte offset of the code point
    std::size_t length; // its length in bytes
};

/** The code points of `text`; nullopt-like empty result plus `valid = false` on invalid UTF-8. */
std::vector<CodePoint> codePoints (std::string_view text, bool& valid)
{
    std::vector<CodePoint> result;
    valid = true;
    std::size_t offset = 0;
    while (offset < text.size())
    {
        utf8proc_int32_t value = 0;
        const auto length = utf8proc_iterate (bytes (text) + offset,
                                              static_cast<utf8proc_ssize_t> (text.size() - offset), &value);
        if (length <= 0)
        {
            valid = false;
            return {};
        }
        result.push_back ({ value, offset, static_cast<std::size_t> (length) });
        offset += static_cast<std::size_t> (length);
    }
    return result;
}

/** Foundation's `whitespacesAndNewlines`: Unicode Z* categories, U+0009–U+000D and U+0085. */
bool isWhitespace (utf8proc_int32_t c)
{
    if ((c >= 0x09 && c <= 0x0D) || c == 0x85)
        return true;
    const auto category = utf8proc_category (c);
    return category == UTF8PROC_CATEGORY_ZS || category == UTF8PROC_CATEGORY_ZL
           || category == UTF8PROC_CATEGORY_ZP;
}

bool isDigit (char c) { return c >= '0' && c <= '9'; }

/** Compares two folded strings; ASCII digit runs compare by numeric value. */
int compareNatural (std::string_view a, std::string_view b)
{
    std::size_t i = 0, j = 0;
    while (i < a.size() && j < b.size())
    {
        if (isDigit (a[i]) && isDigit (b[j]))
        {
            auto endA = i, endB = j;
            while (endA < a.size() && isDigit (a[endA]))
                ++endA;
            while (endB < b.size() && isDigit (b[endB]))
                ++endB;
            auto startA = i, startB = j;
            while (startA + 1 < endA && a[startA] == '0')
                ++startA;
            while (startB + 1 < endB && b[startB] == '0')
                ++startB;
            const auto lengthA = endA - startA, lengthB = endB - startB;
            if (lengthA != lengthB)
                return lengthA < lengthB ? -1 : 1;
            if (const auto order = a.substr (startA, lengthA).compare (b.substr (startB, lengthB)); order != 0)
                return order < 0 ? -1 : 1;
            i = endA;
            j = endB;
            continue;
        }
        // UTF-8 byte order is code point order.
        const auto ca = static_cast<unsigned char> (a[i]), cb = static_cast<unsigned char> (b[j]);
        if (ca != cb)
            return ca < cb ? -1 : 1;
        ++i;
        ++j;
    }
    if (i < a.size())
        return 1;
    if (j < b.size())
        return -1;
    return 0;
}
} // namespace

std::string fold (std::string_view utf8)
{
    utf8proc_uint8_t* folded = nullptr;
    const auto length = utf8proc_map (bytes (utf8), static_cast<utf8proc_ssize_t> (utf8.size()), &folded,
                                      static_cast<utf8proc_option_t> (UTF8PROC_COMPOSE | UTF8PROC_CASEFOLD
                                                                      | UTF8PROC_STRIPMARK));
    if (length < 0)
        return std::string (utf8); // invalid UTF-8: compare the bytes as they are
    std::string result (reinterpret_cast<const char*> (folded), static_cast<std::size_t> (length));
    std::free (folded);
    return result;
}

bool equalsFolded (std::string_view a, std::string_view b) { return fold (a) == fold (b); }

bool containsFolded (std::string_view haystack, std::string_view needle)
{
    if (needle.empty())
        return false;
    const auto foldedNeedle = fold (needle);
    return ! foldedNeedle.empty() && fold (haystack).find (foldedNeedle) != std::string::npos;
}

int naturalCompare (std::string_view a, std::string_view b)
{
    if (const auto order = compareNatural (fold (a), fold (b)); order != 0)
        return order;
    if (const auto order = compareNatural (a, b); order != 0)
        return order;
    const auto exact = a.compare (b);
    return exact < 0 ? -1 : (exact > 0 ? 1 : 0);
}

std::string trimWhitespace (std::string_view utf8)
{
    bool valid = true;
    const auto points = codePoints (utf8, valid);
    if (! valid)
        return std::string (utf8);
    std::size_t first = 0, last = points.size();
    while (first < last && isWhitespace (points[first].value))
        ++first;
    while (last > first && isWhitespace (points[last - 1].value))
        --last;
    if (first == last)
        return {};
    const auto begin = points[first].offset;
    const auto end = points[last - 1].offset + points[last - 1].length;
    return std::string (utf8.substr (begin, end - begin));
}

std::string prefixCharacters (std::string_view utf8, std::size_t count)
{
    bool valid = true;
    const auto points = codePoints (utf8, valid);
    if (! valid)
        return std::string (utf8.substr (0, count));
    if (count == 0 || points.empty())
        return {};
    utf8proc_int32_t state = 0;
    std::size_t characters = 1;
    for (std::size_t index = 1; index < points.size(); ++index)
    {
        if (utf8proc_grapheme_break_stateful (points[index - 1].value, points[index].value, &state))
        {
            if (characters == count)
                return std::string (utf8.substr (0, points[index].offset));
            ++characters;
        }
    }
    return std::string (utf8);
}
} // namespace gc::text
