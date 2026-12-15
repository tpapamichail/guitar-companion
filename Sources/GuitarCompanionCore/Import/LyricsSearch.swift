import Foundation

/// User-initiated lookup only. Duration is used locally to rank recordings.
public actor LyricsSearch {
    public static let shared = LyricsSearch()
    private var nextRequest = Date.distantPast
    private var busy = false

    public struct Match: Identifiable, Sendable {
        public let id: Int
        public let title: String
        public let artist: String
        public let duration: Double
        public let text: String
        public let isSynced: Bool
    }

    private struct Record: Decodable {
        let id: Int
        let trackName: String
        let artistName: String
        let duration: Double
        let instrumental: Bool?
        let syncedLyrics: String?
        let plainLyrics: String?
    }

    static func request(title: String, artist: String) -> URLRequest {
        var url = URLComponents(string: "https://lrclib.net/api/search")!
        let name = artist.trimmingCharacters(in: .whitespacesAndNewlines)
        url.queryItems = [URLQueryItem(name: "track_name", value: title)]
        if !name.isEmpty { url.queryItems?.append(URLQueryItem(name: "artist_name", value: name)) }
        url.percentEncodedQuery = url.percentEncodedQuery?.replacingOccurrences(of: "+", with: "%2B")
        var request = URLRequest(url: url.url!, timeoutInterval: 15)
        let version = Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String ?? "0.1.0"
        request.setValue("Guitar Companion v\(version) (https://github.com/tpapamichail/guitar-companion)",
                         forHTTPHeaderField: "User-Agent")
        return request
    }

    static func matches(_ data: Data, duration: Double) throws -> [Match] {
        let records = try JSONDecoder().decode([Record].self, from: data)
        return records.compactMap { record -> Match? in
            guard record.instrumental != true else { return nil }
            let synced = record.syncedLyrics?.trimmingCharacters(in: .whitespacesAndNewlines) ?? ""
            let timed = !synced.isEmpty && Lyrics(synced).isSynced
            let text = timed ? synced : record.plainLyrics?.trimmingCharacters(in: .whitespacesAndNewlines) ?? ""
            guard !text.isEmpty else { return nil }
            return Match(id: record.id, title: record.trackName, artist: record.artistName,
                         duration: record.duration, text: text, isSynced: timed)
        }.sorted { a, b in
            let da = abs(a.duration - duration), db = abs(b.duration - duration)
            if (da <= 2) != (db <= 2) { return da <= 2 }
            if a.isSynced != b.isSynced { return a.isSynced }
            return da < db
        }
    }

    public enum Failure: Error { case throttled, unavailable }

    public func search(title: String, artist: String, duration: Double) async throws -> [Match] {
        guard !busy, Date() >= nextRequest else { throw Failure.throttled }
        busy = true
        defer { busy = false }
        let (data, response) = try await URLSession.shared.data(for: Self.request(title: title, artist: artist))
        nextRequest = Date().addingTimeInterval(0.3)
        guard let http = response as? HTTPURLResponse else { throw Failure.unavailable }
        if http.statusCode == 429 {
            let seconds = Double(http.value(forHTTPHeaderField: "Retry-After") ?? "") ?? 60
            nextRequest = Date().addingTimeInterval(max(1, seconds) * Double.random(in: 1...1.3))
            throw Failure.throttled
        }
        guard http.statusCode == 200 else { throw Failure.unavailable }
        return try Self.matches(data, duration: duration)
    }
}
