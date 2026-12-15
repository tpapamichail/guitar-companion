import Foundation
import Testing
@testable import GuitarCompanionCore

@Suite struct LibraryQueryTests {
    func songs() -> [Song] {
        var a = sampleSong(title: "Wish You Were Here", imported: Date(timeIntervalSince1970: 3))
        a.artist = "Floyd Tribute"; a.isFavorite = true
        var b = sampleSong(title: "Άσπρη Μέρα", imported: Date(timeIntervalSince1970: 1))
        b.artist = "Ελληνική Μπάντα"; b.lastPracticed = Date(timeIntervalSince1970: 50)
        var c = sampleSong(title: "Blues in A", imported: Date(timeIntervalSince1970: 2))
        c.artist = "Practice Trio"; c.lastPracticed = Date(timeIntervalSince1970: 90)
        return [a, b, c]
    }

    @Test func filterByArtistIgnoresCaseAndCombinesWithSearch() {
        var extra = sampleSong(title: "Shine On", imported: Date(timeIntervalSince1970: 4))
        extra.artist = "floyd tribute"
        let all = songs() + [extra]
        #expect(LibraryQuery(artist: "Floyd Tribute").apply(to: all).map(\.title) == ["Shine On", "Wish You Were Here"])
        #expect(LibraryQuery(search: "wish", artist: "Floyd Tribute").apply(to: all).map(\.title) == ["Wish You Were Here"])
    }

    @Test func artistListIsUniqueSortedAndSkipsUnknown() {
        var unknown = sampleSong(title: "Demo"); unknown.artist = "  "
        var dup = sampleSong(title: "Other"); dup.artist = "practice trio"
        #expect(LibraryQuery.artists(in: songs() + [unknown, dup]) == ["Floyd Tribute", "Practice Trio", "Ελληνική Μπάντα"])
    }

    @Test func allSortedByDateImportedNewestFirst() {
        #expect(LibraryQuery().apply(to: songs()).map(\.title) == ["Wish You Were Here", "Blues in A", "Άσπρη Μέρα"])
    }

    @Test func sortByTitleIsLocaleAware() {
        let q = LibraryQuery(sort: .title)
        #expect(q.apply(to: songs()).map(\.title) == ["Blues in A", "Wish You Were Here", "Άσπρη Μέρα"])
    }

    @Test func favoritesSection() {
        #expect(LibraryQuery(section: .favorites).apply(to: songs()).map(\.title) == ["Wish You Were Here"])
    }

    @Test func recentSectionShowsPracticedSongsMostRecentFirst() {
        #expect(LibraryQuery(section: .recent).apply(to: songs()).map(\.title) == ["Blues in A", "Άσπρη Μέρα"])
    }

    @Test func searchMatchesTitleArtistAlbumIgnoringCaseAndAccents() {
        #expect(LibraryQuery(search: "ασπρη").apply(to: songs()).map(\.title) == ["Άσπρη Μέρα"])
        #expect(LibraryQuery(search: "trio").apply(to: songs()).map(\.title) == ["Blues in A"])
        #expect(LibraryQuery(search: "  ").apply(to: songs()).count == 3)
    }
}

@Suite struct TimeFormattingTests {
    @Test(arguments: [(0.0, "0:00"), (5.4, "0:05"), (65, "1:05"), (3600 + 61, "1:01:01"), (-3, "0:00"), (.nan, "0:00")])
    func formats(seconds: Double, expected: String) {
        #expect(TimeFormatting.clock(seconds) == expected)
    }
}
