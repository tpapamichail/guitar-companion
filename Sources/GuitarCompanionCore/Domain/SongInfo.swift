import Foundation

public enum SongInfoError: Error, LocalizedError, Equatable {
    case emptyTitle
    public var errorDescription: String? { "A song needs a title." }
}

extension Song {
    /// The song with edited, trimmed title, artist and album.
    public func withInfo(title: String, artist: String, album: String) throws -> Song {
        let title = title.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !title.isEmpty else { throw SongInfoError.emptyTitle }
        var song = self
        song.title = title
        song.artist = artist.trimmingCharacters(in: .whitespacesAndNewlines)
        song.album = album.trimmingCharacters(in: .whitespacesAndNewlines)
        return song
    }
}

/// What a web page says about its media, and the song title / artist it suggests.
public struct WebMetadata: Hashable, Sendable {
    public var title: String?
    public var uploader: String?
    public var artist: String?
    public var track: String?

    public init(title: String?, uploader: String?, artist: String?, track: String?) {
        self.title = title
        self.uploader = uploader
        self.artist = artist
        self.track = track
    }

    /// Parses the JSON object yt-dlp prints for `%(.{title,uploader,artist,track})j`.
    public init?(jsonLine: String) {
        guard jsonLine.hasPrefix("{"),
              let object = try? JSONSerialization.jsonObject(with: Data(jsonLine.utf8)) as? [String: Any] else { return nil }
        func text(_ key: String) -> String? {
            (object[key] as? String)?.trimmingCharacters(in: .whitespacesAndNewlines).nonEmpty
        }
        self.init(title: text("title"), uploader: text("uploader"), artist: text("artist"), track: text("track"))
    }

    public var suggestedTitle: String? {
        if let track { return track }
        guard let title else { return nil }
        let cleaned = Self.removingDecorations(title)
        return (Self.split(cleaned)?.title ?? cleaned).nonEmpty
    }

    public var suggestedArtist: String? {
        if let artist { return artist }
        if let title, let split = Self.split(Self.removingDecorations(title)) { return split.artist }
        guard let uploader else { return nil }
        let trimmed = uploader.replacingOccurrences(of: " - Topic", with: "")
            .replacingOccurrences(of: "VEVO", with: "").trimmingCharacters(in: .whitespaces)
        return trimmed.nonEmpty
    }

    private static let decorationWords = ["official", "video", "audio", "lyric", "hd", "4k", "visualizer",
                                          "remaster", "mv", "clip"]

    /// Drops "(Official Video)", "[HD]" and similar groups.
    static func removingDecorations(_ title: String) -> String {
        var result = title
        for (open, close) in [("(", ")"), ("[", "]")] {
            while let start = result.range(of: open, options: .backwards),
                  let end = result.range(of: close, range: start.upperBound..<result.endIndex) {
                let inside = result[start.upperBound..<end.lowerBound].lowercased()
                guard decorationWords.contains(where: { inside.contains($0) }) else { break }
                result.removeSubrange(start.lowerBound..<end.upperBound)
            }
        }
        return result.split(separator: " ").joined(separator: " ")
    }

    /// "Artist - Title" (hyphen, en or em dash).
    static func split(_ title: String) -> (artist: String, title: String)? {
        for separator in [" - ", " – ", " — "] {
            if let range = title.range(of: separator) {
                let artist = title[..<range.lowerBound].trimmingCharacters(in: .whitespaces)
                let name = title[range.upperBound...].trimmingCharacters(in: .whitespaces)
                if !artist.isEmpty, !name.isEmpty { return (artist, name) }
            }
        }
        return nil
    }
}

extension String {
    var nonEmpty: String? { isEmpty ? nil : self }
}
