import Foundation

public enum LibrarySection: String, CaseIterable, Hashable, Sendable {
    case all, favorites, recent
}

public enum LibrarySort: String, CaseIterable, Sendable {
    case dateImported, title, artist
}

/// Search, filtering and sorting for the library list.
public struct LibraryQuery: Equatable, Sendable {
    public var section: LibrarySection
    public var search: String
    public var sort: LibrarySort
    /// Only songs by this artist (case-insensitive), or all when nil.
    public var artist: String?

    public init(section: LibrarySection = .all, search: String = "", sort: LibrarySort = .dateImported,
                artist: String? = nil) {
        self.section = section
        self.search = search
        self.sort = sort
        self.artist = artist
    }

    public var isFiltered: Bool {
        section != .all || artist != nil || !search.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty
    }

    public mutating func clearFilters() { self = LibraryQuery(sort: sort) }

    /// Distinct artist names for the sidebar (first spelling wins), sorted.
    public static func artists(in songs: [Song]) -> [String] {
        var seen: [String: String] = [:]
        for song in songs {
            let name = song.artist.trimmingCharacters(in: .whitespacesAndNewlines)
            guard !name.isEmpty else { continue }
            let key = name.folding(options: [.caseInsensitive, .diacriticInsensitive], locale: nil)
            if seen[key] == nil { seen[key] = name }
        }
        return seen.values.sorted { $0.localizedStandardCompare($1) == .orderedAscending }
    }

    public func apply(to songs: [Song]) -> [Song] {
        var result = songs
        switch section {
        case .all: break
        case .favorites: result = result.filter(\.isFavorite)
        case .recent: result = result.filter { $0.lastPracticed != nil }
        }
        if let artist {
            result = result.filter {
                $0.artist.trimmingCharacters(in: .whitespacesAndNewlines)
                    .compare(artist, options: [.caseInsensitive, .diacriticInsensitive]) == .orderedSame
            }
        }
        let needle = search.trimmingCharacters(in: .whitespacesAndNewlines)
        if !needle.isEmpty {
            result = result.filter { song in
                [song.title, song.artist, song.album].contains {
                    $0.range(of: needle, options: [.caseInsensitive, .diacriticInsensitive]) != nil
                }
            }
        }
        if section == .recent {
            return result.sorted { ($0.lastPracticed ?? .distantPast) > ($1.lastPracticed ?? .distantPast) }
        }
        switch sort {
        case .dateImported: return result.sorted { $0.dateImported > $1.dateImported }
        case .title: return result.sorted { $0.title.localizedStandardCompare($1.title) == .orderedAscending }
        case .artist: return result.sorted { $0.artist.localizedStandardCompare($1.artist) == .orderedAscending }
        }
    }
}

public enum TimeFormatting {
    public static func clock(_ seconds: Double) -> String {
        guard seconds.isFinite, seconds > 0 else { return "0:00" }
        let total = Int(seconds)
        let h = total / 3600, m = (total % 3600) / 60, s = total % 60
        return h > 0 ? String(format: "%d:%02d:%02d", h, m, s) : String(format: "%d:%02d", m, s)
    }
}
