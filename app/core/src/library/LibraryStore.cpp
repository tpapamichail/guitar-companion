#include "gc/library/LibraryStore.h"

#include "gc/persist/SongCodec.h"

#include <sqlite3.h>

#include <functional>
#include <limits>
#include <mutex>
#include <string_view>

namespace gc
{
namespace
{
// Verbatim from the Swift app's LibraryStore (plan §4.1): SQLite stores the CREATE
// text as written, so even the whitespace must match.
constexpr const char* schemaSQL = R"(CREATE TABLE IF NOT EXISTS songs (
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
)";

constexpr const char* upsertSQL = R"(INSERT INTO songs (id, title, artist, date_imported, last_practiced, favorite, document)
VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7)
ON CONFLICT(id) DO UPDATE SET title=?2, artist=?3, date_imported=?4,
    last_practiced=?5, favorite=?6, document=?7;
)";

constexpr const char* allSongsSQL = "SELECT document FROM songs ORDER BY date_imported DESC;";
constexpr const char* deleteSQL = "DELETE FROM songs WHERE id = ?1;";
constexpr const char* recordSQL =
    "INSERT OR REPLACE INTO practice_sessions (id, song_id, start, seconds) VALUES (?1, ?2, ?3, ?4);";
constexpr const char* sessionsSQL =
    "SELECT id, song_id, start, seconds FROM practice_sessions WHERE start >= ?1 ORDER BY start;";

std::string errorPrefix (const std::string& message) { return "Library database error: " + message; }

void bindText (sqlite3_stmt* statement, int index, std::string_view text)
{
    sqlite3_bind_text64 (statement, index, text.data(), static_cast<sqlite3_uint64> (text.size()), SQLITE_TRANSIENT,
                         SQLITE_UTF8);
}

std::optional<Uuid> columnUuid (sqlite3_stmt* statement, int column)
{
    const auto* text = sqlite3_column_text (statement, column);
    if (text == nullptr)
        return std::nullopt;
    return Uuid::parse (std::string_view (reinterpret_cast<const char*> (text),
                                          static_cast<std::size_t> (sqlite3_column_bytes (statement, column))));
}
} // namespace

LibraryStoreError::LibraryStoreError (const std::string& message) : std::runtime_error (errorPrefix (message)) {}

struct LibraryStore::Impl
{
    sqlite3* db = nullptr;
    std::mutex lock;

    ~Impl() { sqlite3_close (db); }

    LibraryStoreError error() const { return LibraryStoreError (sqlite3_errmsg (db)); }

    void exec (const char* sql)
    {
        const std::scoped_lock guard (lock);
        if (sqlite3_exec (db, sql, nullptr, nullptr, nullptr) != SQLITE_OK)
            throw error();
    }

    void withStatement (const char* sql, const std::function<void (sqlite3_stmt*)>& body)
    {
        const std::scoped_lock guard (lock);
        sqlite3_stmt* statement = nullptr;
        if (sqlite3_prepare_v2 (db, sql, -1, &statement, nullptr) != SQLITE_OK)
            throw error();
        struct Finalizer
        {
            sqlite3_stmt* statement;
            ~Finalizer() { sqlite3_finalize (statement); }
        } finalizer { statement };
        body (statement);
    }

    void stepDone (sqlite3_stmt* statement)
    {
        if (sqlite3_step (statement) != SQLITE_DONE)
            throw error();
    }
};

LibraryStore::LibraryStore (const juce::File& databaseFile) : impl (std::make_unique<Impl>())
{
    // sqlite3_open_v2 takes UTF-8 paths on every OS (also on Windows).
    if (sqlite3_open_v2 (databaseFile.getFullPathName().toRawUTF8(), &impl->db,
                         SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX, nullptr)
        != SQLITE_OK)
        throw LibraryStoreError ("cannot open " + databaseFile.getFileName().toStdString());
    impl->exec ("PRAGMA journal_mode=WAL;");
    impl->exec (schemaSQL);
}

LibraryStore::~LibraryStore() = default;

void LibraryStore::upsert (const Song& song)
{
    const auto document = persist::encodeSongDocument (song);
    impl->withStatement (upsertSQL, [&] (sqlite3_stmt* statement)
    {
        bindText (statement, 1, song.id.upperString());
        bindText (statement, 2, song.title);
        bindText (statement, 3, song.artist);
        sqlite3_bind_double (statement, 4, song.dateImported.unixSeconds());
        if (song.lastPracticed.has_value())
            sqlite3_bind_double (statement, 5, song.lastPracticed->unixSeconds());
        else
            sqlite3_bind_null (statement, 5);
        sqlite3_bind_int (statement, 6, song.isFavorite ? 1 : 0);
        sqlite3_bind_blob64 (statement, 7, document.data(), static_cast<sqlite3_uint64> (document.size()),
                             SQLITE_TRANSIENT);
        impl->stepDone (statement);
    });
}

std::vector<Song> LibraryStore::allSongs() const
{
    std::vector<Song> songs;
    impl->withStatement (allSongsSQL, [&] (sqlite3_stmt* statement)
    {
        while (sqlite3_step (statement) == SQLITE_ROW)
        {
            const auto* blob = sqlite3_column_blob (statement, 0);
            if (blob == nullptr)
                continue;
            const std::string_view document (static_cast<const char*> (blob),
                                             static_cast<std::size_t> (sqlite3_column_bytes (statement, 0)));
            // A row that no longer decodes is skipped rather than hiding the whole library.
            if (auto song = persist::tryDecodeSongDocument (document))
                songs.push_back (std::move (*song));
        }
    });
    return songs;
}

void LibraryStore::deleteSong (const Uuid& id)
{
    impl->withStatement (deleteSQL, [&] (sqlite3_stmt* statement)
    {
        bindText (statement, 1, id.upperString());
        impl->stepDone (statement);
    });
}

void LibraryStore::record (const PracticeSession& session)
{
    impl->withStatement (recordSQL, [&] (sqlite3_stmt* statement)
    {
        bindText (statement, 1, session.id.upperString());
        if (session.songID.has_value())
            bindText (statement, 2, session.songID->upperString());
        else
            sqlite3_bind_null (statement, 2);
        // Unlike the songs table, sessions store reference-date seconds (as the Swift app does).
        sqlite3_bind_double (statement, 3, session.start.sinceReferenceDate);
        sqlite3_bind_double (statement, 4, session.seconds);
        impl->stepDone (statement);
    });
}

std::vector<PracticeSession> LibraryStore::sessions (std::optional<Date> since) const
{
    std::vector<PracticeSession> result;
    impl->withStatement (sessionsSQL, [&] (sqlite3_stmt* statement)
    {
        sqlite3_bind_double (statement, 1,
                             since.has_value() ? since->sinceReferenceDate : -std::numeric_limits<double>::max());
        while (sqlite3_step (statement) == SQLITE_ROW)
        {
            const auto id = columnUuid (statement, 0);
            if (! id.has_value())
                continue;
            PracticeSession session;
            session.id = *id;
            session.songID = columnUuid (statement, 1);
            session.start = Date { sqlite3_column_double (statement, 2) };
            session.seconds = sqlite3_column_double (statement, 3);
            result.push_back (session);
        }
    });
    return result;
}
} // namespace gc
