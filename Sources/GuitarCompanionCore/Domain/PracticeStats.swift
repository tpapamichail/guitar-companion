import Foundation

/// Time spent playing one song in one sitting.
public struct PracticeSession: Codable, Hashable, Sendable, Identifiable {
    public var id: UUID
    /// nil when the song has since been deleted or for practice without a song.
    public var songID: UUID?
    public var start: Date
    /// Seconds the transport was actually playing.
    public var seconds: Double

    public init(id: UUID = UUID(), songID: UUID?, start: Date, seconds: Double) {
        self.id = id
        self.songID = songID
        self.start = start
        self.seconds = seconds
    }
}

/// Turns transport events into practice sessions.
public struct PracticeTracker: Sendable {
    /// Sessions shorter than this are not worth recording.
    public static let minimumSeconds: Double = 10
    /// A pause longer than this ends the session.
    public static let maximumPause: TimeInterval = 30 * 60

    private var songID: UUID?
    private var start: Date?
    private var playingSince: Date?
    private var lastActivity: Date?
    private var seconds: Double = 0

    public init() {}

    /// Returns the session that this start closes, if any.
    @discardableResult
    public mutating func playbackStarted(song: UUID, at date: Date) -> PracticeSession? {
        var closed: PracticeSession?
        let pausedTooLong = lastActivity.map { date.timeIntervalSince($0) > Self.maximumPause } ?? false
        if start != nil, songID != song || pausedTooLong {
            closed = finish(at: date)
        }
        if start == nil {
            start = date
            songID = song
            seconds = 0
        }
        if playingSince == nil { playingSince = date }
        lastActivity = date
        return closed
    }

    public mutating func playbackStopped(at date: Date) {
        guard let since = playingSince else { return }
        seconds += max(0, date.timeIntervalSince(since))
        playingSince = nil
        lastActivity = date
    }

    /// Ends the current session (song closed, app quitting).
    public mutating func finish(at date: Date) -> PracticeSession? {
        playbackStopped(at: date)
        defer { self = PracticeTracker() }
        guard let start, seconds >= Self.minimumSeconds else { return nil }
        return PracticeSession(songID: songID, start: start, seconds: seconds)
    }
}

/// Aggregates for the statistics screen.
public struct PracticeStats: Sendable {
    public struct Day: Hashable, Sendable {
        public var date: Date
        public var seconds: Double
    }
    public struct SongTotal: Hashable, Sendable {
        public var songID: UUID
        public var seconds: Double
    }

    public var totalSeconds: Double
    public var thisWeekSeconds: Double
    /// The last seven days, oldest first, ending today.
    public var lastDays: [Day]
    /// Consecutive days with practice, ending today or yesterday.
    public var streakDays: Int
    /// Most practised songs, longest first (at most five).
    public var topSongs: [SongTotal]

    public init(sessions: [PracticeSession], now: Date, calendar: Calendar = .current) {
        var perDay: [Date: Double] = [:]
        for s in sessions { perDay[calendar.startOfDay(for: s.start), default: 0] += s.seconds }
        totalSeconds = sessions.reduce(0) { $0 + $1.seconds }

        let weekStart = calendar.dateInterval(of: .weekOfYear, for: now)?.start ?? calendar.startOfDay(for: now)
        thisWeekSeconds = sessions.filter { $0.start >= weekStart && $0.start <= now }.reduce(0) { $0 + $1.seconds }

        let today = calendar.startOfDay(for: now)
        lastDays = (0..<7).reversed().map { back in
            let date = calendar.date(byAdding: .day, value: -back, to: today)!
            return Day(date: date, seconds: perDay[date] ?? 0)
        }

        var streak = 0
        var cursor = (perDay[today] ?? 0) > 0 ? today : calendar.date(byAdding: .day, value: -1, to: today)!
        while (perDay[cursor] ?? 0) > 0 {
            streak += 1
            cursor = calendar.date(byAdding: .day, value: -1, to: cursor)!
        }
        streakDays = streak

        var perSong: [UUID: Double] = [:]
        for s in sessions { if let id = s.songID { perSong[id, default: 0] += s.seconds } }
        topSongs = perSong.map { SongTotal(songID: $0.key, seconds: $0.value) }
            .sorted { ($0.seconds, $1.songID.uuidString) > ($1.seconds, $0.songID.uuidString) }
            .prefix(5).map { $0 }
    }
}

public enum PracticeDuration: Equatable, Sendable {
    case seconds(Int), minutes(Int), hours(Int, minutes: Int)

    public init(seconds: Double) {
        if seconds > 0 && seconds.rounded() < 60 {
            self = .seconds(max(1, Int(seconds.rounded())))
        } else {
            let minutes = max(0, Int((seconds / 60).rounded()))
            self = minutes < 60 ? .minutes(minutes) : .hours(minutes / 60, minutes: minutes % 60)
        }
    }
}
