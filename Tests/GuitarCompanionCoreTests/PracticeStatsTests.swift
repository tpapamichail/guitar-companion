import Foundation
import Testing
@testable import GuitarCompanionCore

private let calendar: Calendar = {
    var c = Calendar(identifier: .gregorian)
    c.timeZone = TimeZone(identifier: "Europe/Athens")!
    c.firstWeekday = 2  // Monday
    return c
}()

/// 2026-03-11 (a Wednesday) at `hour`:00 Athens time, shifted by `days`.
private func day(_ days: Int, hour: Int = 18) -> Date {
    let base = calendar.date(from: DateComponents(year: 2026, month: 3, day: 11, hour: hour))!
    return calendar.date(byAdding: .day, value: days, to: base)!
}

@Suite struct PracticeTrackerTests {
    @Test func countsOnlyPlayingTime() {
        let song = UUID()
        var tracker = PracticeTracker()
        tracker.playbackStarted(song: song, at: day(0))
        tracker.playbackStopped(at: day(0).addingTimeInterval(60))
        tracker.playbackStarted(song: song, at: day(0).addingTimeInterval(300))
        tracker.playbackStopped(at: day(0).addingTimeInterval(330))
        let session = tracker.finish(at: day(0).addingTimeInterval(400))
        #expect(session?.songID == song)
        #expect(session?.seconds == 90)
        #expect(session?.start == day(0))
    }

    @Test func switchingSongsClosesTheSession() {
        let a = UUID(), b = UUID()
        var tracker = PracticeTracker()
        tracker.playbackStarted(song: a, at: day(0))
        let closed = tracker.playbackStarted(song: b, at: day(0).addingTimeInterval(45))
        #expect(closed?.songID == a)
        #expect(closed?.seconds == 45)
        let last = tracker.finish(at: day(0).addingTimeInterval(65))
        #expect(last?.songID == b)
        #expect(last?.seconds == 20)
    }

    @Test func ignoresVeryShortSessions() {
        var tracker = PracticeTracker()
        tracker.playbackStarted(song: UUID(), at: day(0))
        #expect(tracker.finish(at: day(0).addingTimeInterval(5)) == nil)
        #expect(tracker.finish(at: day(0).addingTimeInterval(50)) == nil)
    }

    @Test func longPauseStartsANewSession() {
        let song = UUID()
        var tracker = PracticeTracker()
        tracker.playbackStarted(song: song, at: day(0))
        tracker.playbackStopped(at: day(0).addingTimeInterval(120))
        let closed = tracker.playbackStarted(song: song, at: day(0).addingTimeInterval(3_600))
        #expect(closed?.seconds == 120)
        #expect(tracker.finish(at: day(0).addingTimeInterval(3_660))?.start == day(0).addingTimeInterval(3_600))
    }
}

@Suite struct PracticeStatsTests {
    let a = UUID(), b = UUID()

    var sessions: [PracticeSession] {
        [
            PracticeSession(songID: a, start: day(0), seconds: 600),          // Wed
            PracticeSession(songID: b, start: day(0, hour: 9), seconds: 300), // Wed
            PracticeSession(songID: a, start: day(-1), seconds: 1_200),       // Tue
            PracticeSession(songID: a, start: day(-2), seconds: 60),          // Mon
            PracticeSession(songID: b, start: day(-4), seconds: 900),         // Sat (last week), streak broken on Sun
            PracticeSession(songID: b, start: day(-10), seconds: 100),
        ]
    }

    @Test func summarisesTheWeekDaysStreakAndTopSongs() {
        let stats = PracticeStats(sessions: sessions, now: day(0, hour: 22), calendar: calendar)
        #expect(stats.thisWeekSeconds == 600 + 300 + 1_200 + 60)
        #expect(stats.totalSeconds == 3_160)
        #expect(stats.streakDays == 3)
        #expect(stats.lastDays.count == 7)
        #expect(stats.lastDays.last?.seconds == 900)
        #expect(stats.lastDays.map(\.seconds) == [0, 0, 900, 0, 60, 1_200, 900])
        #expect(stats.topSongs.map(\.songID) == [a, b])
        #expect(stats.topSongs.first?.seconds == 1_860)
    }

    @Test func streakSurvivesUntilTheDayEnds() {
        // Nothing yet today: a streak ending yesterday still counts.
        let stats = PracticeStats(sessions: sessions.filter { $0.start < day(0, hour: 0) },
                                  now: day(0, hour: 8), calendar: calendar)
        #expect(stats.streakDays == 2)
        let broken = PracticeStats(sessions: sessions.filter { $0.start < day(-1, hour: 0) },
                                   now: day(0, hour: 8), calendar: calendar)
        #expect(broken.streakDays == 0)
    }

    @Test func emptyHistory() {
        let stats = PracticeStats(sessions: [], now: day(0), calendar: calendar)
        #expect(stats.totalSeconds == 0)
        #expect(stats.streakDays == 0)
        #expect(stats.topSongs.isEmpty)
        #expect(stats.lastDays.allSatisfy { $0.seconds == 0 })
    }
}

@Suite struct PracticeSessionStoreTests {
    @Test func sessionsPersistAndFilterByDate() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let url = dir.appendingPathComponent("library.sqlite")
        let first = PracticeSession(songID: UUID(), start: day(-3), seconds: 120)
        let second = PracticeSession(songID: nil, start: day(0), seconds: 30.5)
        do {
            let store = try LibraryStore(databaseURL: url)
            try store.record(first)
            try store.record(second)
        }
        let store = try LibraryStore(databaseURL: url)
        #expect(try store.sessions() == [first, second])
        #expect(try store.sessions(since: day(-1)) == [second])
    }
}
