#include "gc/library/LibraryQuery.h"

#include "gc/support/TextFold.h"

#include <algorithm>
#include <map>

namespace gc
{
bool LibraryQuery::isFiltered() const
{
    return section != LibrarySection::all || artist.has_value() || ! text::trimWhitespace (search).empty();
}

void LibraryQuery::clearFilters()
{
    LibraryQuery cleared;
    cleared.sort = sort;
    *this = std::move (cleared);
}

std::vector<std::string> LibraryQuery::artists (const std::vector<Song>& songs)
{
    std::map<std::string, std::string> seen; // folded key → first spelling
    for (const auto& song : songs)
    {
        auto name = text::trimWhitespace (song.artist);
        if (name.empty())
            continue;
        seen.try_emplace (text::fold (name), std::move (name));
    }
    std::vector<std::string> result;
    result.reserve (seen.size());
    for (auto& entry : seen)
        result.push_back (std::move (entry.second));
    std::sort (result.begin(), result.end(),
               [] (const std::string& a, const std::string& b) { return text::naturalCompare (a, b) < 0; });
    return result;
}

std::vector<Song> LibraryQuery::apply (const std::vector<Song>& songs) const
{
    std::vector<Song> result;
    const auto needle = text::trimWhitespace (search);
    for (const auto& song : songs)
    {
        if (section == LibrarySection::favorites && ! song.isFavorite)
            continue;
        if (section == LibrarySection::recent && ! song.lastPracticed.has_value())
            continue;
        if (artist.has_value() && ! text::equalsFolded (text::trimWhitespace (song.artist), *artist))
            continue;
        if (! needle.empty() && ! text::containsFolded (song.title, needle)
            && ! text::containsFolded (song.artist, needle) && ! text::containsFolded (song.album, needle))
            continue;
        result.push_back (song);
    }

    auto sortBy = [&result] (auto&& before) { std::stable_sort (result.begin(), result.end(), before); };
    if (section == LibrarySection::recent)
    {
        sortBy ([] (const Song& a, const Song& b) { return *a.lastPracticed > *b.lastPracticed; });
        return result;
    }
    switch (sort)
    {
        case LibrarySort::dateImported:
            sortBy ([] (const Song& a, const Song& b) { return a.dateImported > b.dateImported; });
            break;
        case LibrarySort::title:
            sortBy ([] (const Song& a, const Song& b) { return text::naturalCompare (a.title, b.title) < 0; });
            break;
        case LibrarySort::artist:
            sortBy ([] (const Song& a, const Song& b) { return text::naturalCompare (a.artist, b.artist) < 0; });
            break;
    }
    return result;
}
} // namespace gc
