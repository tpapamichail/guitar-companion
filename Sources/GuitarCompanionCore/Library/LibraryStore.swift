import Foundation
import SQLite3

public enum LibraryStoreError: Error, LocalizedError {
    case sqlite(String)
    public var errorDescription: String? {
        if case .sqlite(let message) = self { return "Library database error: \(message)" }
        return nil
    }
}

/// SQLite-backed song library. Each song is stored as a JSON document plus a
/// few indexed columns for sorting and searching. All statements are prepared
/// with bound parameters; no SQL is ever built from user strings.
public final class LibraryStore: @unchecked Sendable {
    private var db: OpaquePointer?
    private let lock = NSLock()
    // Default (reference-date) strategy round-trips Date exactly.
    private let encoder = JSONEncoder()
    private let decoder = JSONDecoder()
    private static let transient = unsafeBitCast(-1, to: sqlite3_destructor_type.self)

    public init(databaseURL: URL) throws {
        guard sqlite3_open_v2(databaseURL.path, &db,
                              SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX, nil) == SQLITE_OK
        else { throw LibraryStoreError.sqlite("cannot open \(databaseURL.lastPathComponent)") }
        try exec("PRAGMA journal_mode=WAL;")
        try exec("""
            CREATE TABLE IF NOT EXISTS songs (
                id TEXT PRIMARY KEY,
                title TEXT NOT NULL,
                artist TEXT NOT NULL,
                date_imported REAL NOT NULL,
                last_practiced REAL,
                favorite INTEGER NOT NULL DEFAULT 0,
                document BLOB NOT NULL
            );
            CREATE TABLE IF NOT EXISTS practice_sessions (
                id TEXT PRIMARY KEY,
                song_id TEXT,
                start REAL NOT NULL,
                seconds REAL NOT NULL
            );
            CREATE INDEX IF NOT EXISTS practice_sessions_start ON practice_sessions(start);
            """)
    }

    deinit { sqlite3_close(db) }

    public func upsert(_ song: Song) throws {
        let document = try encoder.encode(song)
        try withStatement("""
            INSERT INTO songs (id, title, artist, date_imported, last_practiced, favorite, document)
            VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7)
            ON CONFLICT(id) DO UPDATE SET title=?2, artist=?3, date_imported=?4,
                last_practiced=?5, favorite=?6, document=?7;
            """) { stmt in
            sqlite3_bind_text(stmt, 1, song.id.uuidString, -1, Self.transient)
            sqlite3_bind_text(stmt, 2, song.title, -1, Self.transient)
            sqlite3_bind_text(stmt, 3, song.artist, -1, Self.transient)
            sqlite3_bind_double(stmt, 4, song.dateImported.timeIntervalSince1970)
            if let last = song.lastPracticed {
                sqlite3_bind_double(stmt, 5, last.timeIntervalSince1970)
            } else {
                sqlite3_bind_null(stmt, 5)
            }
            sqlite3_bind_int(stmt, 6, song.isFavorite ? 1 : 0)
            _ = document.withUnsafeBytes { bytes in
                sqlite3_bind_blob(stmt, 7, bytes.baseAddress, Int32(bytes.count), Self.transient)
            }
            try step(stmt, expecting: SQLITE_DONE)
        }
    }

    public func allSongs() throws -> [Song] {
        var songs: [Song] = []
        try withStatement("SELECT document FROM songs ORDER BY date_imported DESC;") { stmt in
            while sqlite3_step(stmt) == SQLITE_ROW {
                guard let blob = sqlite3_column_blob(stmt, 0) else { continue }
                let data = Data(bytes: blob, count: Int(sqlite3_column_bytes(stmt, 0)))
                // A row that no longer decodes is skipped rather than hiding the whole library.
                if let song = try? decoder.decode(Song.self, from: data) { songs.append(song) }
            }
        }
        return songs
    }

    public func delete(id: UUID) throws {
        try withStatement("DELETE FROM songs WHERE id = ?1;") { stmt in
            sqlite3_bind_text(stmt, 1, id.uuidString, -1, Self.transient)
            try step(stmt, expecting: SQLITE_DONE)
        }
    }

    // MARK: - Practice sessions

    public func record(_ session: PracticeSession) throws {
        try withStatement("INSERT OR REPLACE INTO practice_sessions (id, song_id, start, seconds) VALUES (?1, ?2, ?3, ?4);") { stmt in
            sqlite3_bind_text(stmt, 1, session.id.uuidString, -1, Self.transient)
            if let song = session.songID {
                sqlite3_bind_text(stmt, 2, song.uuidString, -1, Self.transient)
            } else {
                sqlite3_bind_null(stmt, 2)
            }
            sqlite3_bind_double(stmt, 3, session.start.timeIntervalSinceReferenceDate)
            sqlite3_bind_double(stmt, 4, session.seconds)
            try step(stmt, expecting: SQLITE_DONE)
        }
    }

    /// Sessions starting at or after `date` (all when nil), oldest first.
    public func sessions(since date: Date? = nil) throws -> [PracticeSession] {
        var result: [PracticeSession] = []
        try withStatement("SELECT id, song_id, start, seconds FROM practice_sessions WHERE start >= ?1 ORDER BY start;") { stmt in
            sqlite3_bind_double(stmt, 1, date?.timeIntervalSinceReferenceDate ?? -Double.greatestFiniteMagnitude)
            while sqlite3_step(stmt) == SQLITE_ROW {
                guard let idText = sqlite3_column_text(stmt, 0),
                      let id = UUID(uuidString: String(cString: idText)) else { continue }
                let song = sqlite3_column_text(stmt, 1).flatMap { UUID(uuidString: String(cString: $0)) }
                result.append(PracticeSession(id: id, songID: song,
                                              start: Date(timeIntervalSinceReferenceDate: sqlite3_column_double(stmt, 2)),
                                              seconds: sqlite3_column_double(stmt, 3)))
            }
        }
        return result
    }

    // MARK: - SQLite helpers

    private func exec(_ sql: String) throws {
        lock.lock(); defer { lock.unlock() }
        guard sqlite3_exec(db, sql, nil, nil, nil) == SQLITE_OK else { throw error() }
    }

    private func withStatement(_ sql: String, _ body: (OpaquePointer?) throws -> Void) throws {
        lock.lock(); defer { lock.unlock() }
        var stmt: OpaquePointer?
        guard sqlite3_prepare_v2(db, sql, -1, &stmt, nil) == SQLITE_OK else { throw error() }
        defer { sqlite3_finalize(stmt) }
        try body(stmt)
    }

    private func step(_ stmt: OpaquePointer?, expecting code: Int32) throws {
        guard sqlite3_step(stmt) == code else { throw error() }
    }

    private func error() -> LibraryStoreError {
        .sqlite(String(cString: sqlite3_errmsg(db)))
    }
}
