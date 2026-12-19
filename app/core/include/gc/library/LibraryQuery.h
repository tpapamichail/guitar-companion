#pragma once

#include "gc/domain/Song.h"

#include <optional>
#include <string>
#include <vector>

namespace gc
{
enum class LibrarySection
{
    all,
    favorites,
    recent
};

enum class LibrarySort
{
    dateImported,
    title,
    artist
};

/** Search, filtering and sorting for the library list. */
struct LibraryQuery
{
    LibrarySection section = LibrarySection::all;
    std::string search;
    LibrarySort sort = LibrarySort::dateImported;
    /** Only songs by this artist (case- and diacritic-insensitive), or all when nullopt. */
    std::optional<std::string> artist;

    bool isFiltered() const;
    /** Back to an unfiltered query that keeps the sort. */
    void clearFilters();

    /** Distinct artist names for the sidebar (first spelling wins), sorted. */
    static std::vector<std::string> artists (const std::vector<Song>& songs);

    std::vector<Song> apply (const std::vector<Song>& songs) const;

    friend bool operator== (const LibraryQuery&, const LibraryQuery&) = default;
};
} // namespace gc
