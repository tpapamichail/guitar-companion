#pragma once

#include <cstddef>
#include <string>
#include <string_view>

/** Unicode text helpers that stand in for Foundation's string options
    (`.caseInsensitive`, `.diacriticInsensitive`, `localizedStandardCompare`,
    `trimmingCharacters(in: .whitespacesAndNewlines)`, `String.prefix`).
    All strings are UTF-8; invalid UTF-8 is compared byte-wise. Built on utf8proc,
    so results are the same on every OS (they may differ slightly from Foundation,
    plan §6 #11). */
namespace gc::text
{
/** Case- and diacritic-insensitive key: canonical decomposition, combining marks
    removed, Unicode case folding (so Greek final sigma folds to sigma). */
std::string fold (std::string_view utf8);

/** `a` and `b` are equal ignoring case and diacritics. */
bool equalsFolded (std::string_view a, std::string_view b);

/** `haystack` contains `needle` ignoring case and diacritics (an empty needle never matches,
    like `range(of:)`). */
bool containsFolded (std::string_view haystack, std::string_view needle);

/** Finder-like ordering (`localizedStandardCompare`): case- and diacritic-insensitive,
    runs of ASCII digits compare by value. Ties fall back to the exact text so the
    order is total. Returns <0, 0 or >0. */
int naturalCompare (std::string_view a, std::string_view b);

/** Leading and trailing Unicode white space and newlines removed. */
std::string trimWhitespace (std::string_view utf8);

/** The first `count` user-perceived characters (extended grapheme clusters). */
std::string prefixCharacters (std::string_view utf8, std::size_t count);
} // namespace gc::text
