// Port of LibraryQueryTests.swift (LibraryQueryTests + TimeFormattingTests).
#include <catch2/catch_test_macros.hpp>

#include "domain/SampleSong.h"
#include "gc/library/LibraryQuery.h"
#include "gc/library/TimeFormatting.h"

#include <cmath>
#include <limits>

using gc::LibraryQuery;
using gc::LibrarySection;
using gc::LibrarySort;
using gc::Song;

namespace
{
std::vector<Song> songs()
{
    auto a = gc::test::sampleSong ("Wish You Were Here", gc::Date::fromUnix (3));
    a.artist = "Floyd Tribute";
    a.isFavorite = true;
    auto b = gc::test::sampleSong ("Άσπρη Μέρα", gc::Date::fromUnix (1));
    b.artist = "Ελληνική Μπάντα";
    b.lastPracticed = gc::Date::fromUnix (50);
    auto c = gc::test::sampleSong ("Blues in A", gc::Date::fromUnix (2));
    c.artist = "Practice Trio";
    c.lastPracticed = gc::Date::fromUnix (90);
    return { a, b, c };
}

std::vector<std::string> titles (const std::vector<Song>& list)
{
    std::vector<std::string> result;
    for (const auto& song : list)
        result.push_back (song.title);
    return result;
}

LibraryQuery query (LibrarySection section = LibrarySection::all, std::string search = {},
                    LibrarySort sort = LibrarySort::dateImported, std::optional<std::string> artist = std::nullopt)
{
    return LibraryQuery { section, std::move (search), sort, std::move (artist) };
}

using Titles = std::vector<std::string>;
} // namespace

TEST_CASE ("LibraryQuery: filter by artist ignores case and combines with search", "[library][query]")
{
    auto extra = gc::test::sampleSong ("Shine On", gc::Date::fromUnix (4));
    extra.artist = "floyd tribute";
    auto all = songs();
    all.push_back (extra);
    CHECK (titles (query ({}, {}, {}, "Floyd Tribute").apply (all)) == Titles { "Shine On", "Wish You Were Here" });
    CHECK (titles (query ({}, "wish", {}, "Floyd Tribute").apply (all)) == Titles { "Wish You Were Here" });
}

TEST_CASE ("LibraryQuery: artist list is unique, sorted and skips unknown", "[library][query]")
{
    auto unknown = gc::test::sampleSong ("Demo");
    unknown.artist = "  ";
    auto dup = gc::test::sampleSong ("Other");
    dup.artist = "practice trio";
    auto list = songs();
    list.push_back (unknown);
    list.push_back (dup);
    CHECK (LibraryQuery::artists (list) == Titles { "Floyd Tribute", "Practice Trio", "Ελληνική Μπάντα" });
}

TEST_CASE ("LibraryQuery: all sorted by date imported, newest first", "[library][query]")
{
    CHECK (titles (query().apply (songs())) == Titles { "Wish You Were Here", "Blues in A", "Άσπρη Μέρα" });
}

TEST_CASE ("LibraryQuery: sort by title is locale aware", "[library][query]")
{
    CHECK (titles (query ({}, {}, LibrarySort::title).apply (songs()))
           == Titles { "Blues in A", "Wish You Were Here", "Άσπρη Μέρα" });
}

TEST_CASE ("LibraryQuery: sort by artist", "[library][query]")
{
    CHECK (titles (query ({}, {}, LibrarySort::artist).apply (songs()))
           == Titles { "Wish You Were Here", "Blues in A", "Άσπρη Μέρα" });
}

TEST_CASE ("LibraryQuery: title sort compares numbers by value", "[library][query]")
{
    std::vector<Song> list { gc::test::sampleSong ("Track 10"), gc::test::sampleSong ("track 9"),
                             gc::test::sampleSong ("Track 1") };
    CHECK (titles (query ({}, {}, LibrarySort::title).apply (list)) == Titles { "Track 1", "track 9", "Track 10" });
}

TEST_CASE ("LibraryQuery: favorites section", "[library][query]")
{
    CHECK (titles (query (LibrarySection::favorites).apply (songs())) == Titles { "Wish You Were Here" });
}

TEST_CASE ("LibraryQuery: recent section shows practiced songs, most recent first", "[library][query]")
{
    CHECK (titles (query (LibrarySection::recent).apply (songs())) == Titles { "Blues in A", "Άσπρη Μέρα" });
}

TEST_CASE ("LibraryQuery: search matches title, artist, album ignoring case and accents", "[library][query]")
{
    CHECK (titles (query ({}, "ασπρη").apply (songs())) == Titles { "Άσπρη Μέρα" });
    CHECK (titles (query ({}, "trio").apply (songs())) == Titles { "Blues in A" });
    CHECK (query ({}, "  ").apply (songs()).size() == 3);
}

TEST_CASE ("LibraryQuery: search matches the album", "[library][query]")
{
    auto list = songs();
    list[1].album = "Ζωντανά";
    CHECK (titles (query ({}, "ζωνταnά").apply (list)).empty());
    CHECK (titles (query ({}, "ΖΩΝΤΑΝΑ").apply (list)) == Titles { "Άσπρη Μέρα" });
}

// PracticeExperienceTests.clearingFiltersRetainsSort
TEST_CASE ("LibraryQuery: clearing filters retains sort", "[library][query]")
{
    auto q = query (LibrarySection::favorites, "   ", LibrarySort::artist, "Band");
    CHECK (q.isFiltered());
    q.clearFilters();
    CHECK (q == query ({}, {}, LibrarySort::artist));
    q.search = "  ";
    CHECK_FALSE (q.isFiltered());
    q.search = "missing";
    CHECK (q.isFiltered());
}

TEST_CASE ("TimeFormatting: clock", "[library][time]")
{
    using gc::TimeFormatting::clock;
    CHECK (clock (0.0) == "0:00");
    CHECK (clock (5.4) == "0:05");
    CHECK (clock (65) == "1:05");
    CHECK (clock (3600 + 61) == "1:01:01");
    CHECK (clock (-3) == "0:00");
    CHECK (clock (std::nan ("")) == "0:00");
    CHECK (clock (std::numeric_limits<double>::infinity()) == "0:00");
}
