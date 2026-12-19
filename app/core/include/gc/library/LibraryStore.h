#pragma once

#include "gc/domain/PracticeStats.h"
#include "gc/domain/Song.h"
#include "gc/support/Uuid.h"

#include <juce_core/juce_core.h>

#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace gc
{
/** A SQLite failure; `what()` reads "Library database error: <message>". */
class LibraryStoreError : public std::runtime_error
{
public:
    explicit LibraryStoreError (const std::string& message);
};

/** SQLite-backed song library, byte-compatible with the Swift app (plan §4.1).

    Each song is stored as its JSON document plus a few indexed columns for sorting.
    All statements use bound parameters; no SQL is built from user strings. Calls are
    serialised by an internal mutex, so one store can be shared between threads.
*/
class LibraryStore
{
public:
    /** Opens (creating if needed) the database and its tables.
        @throws LibraryStoreError when it cannot be opened. */
    explicit LibraryStore (const juce::File& databaseFile);
    ~LibraryStore();

    LibraryStore (const LibraryStore&) = delete;
    LibraryStore& operator= (const LibraryStore&) = delete;

    /** Inserts or replaces the song (by id). @throws LibraryStoreError, or
        std::invalid_argument when the song cannot be encoded (non-finite numbers). */
    void upsert (const Song& song);

    /** Every song that still decodes, newest import first. Rows whose document no
        longer decodes are skipped rather than hiding the whole library. */
    std::vector<Song> allSongs() const;

    void deleteSong (const Uuid& id);

    /** Inserts or replaces a practice session (by id). */
    void record (const PracticeSession& session);

    /** Sessions starting at or after `since` (all when nullopt), oldest first. */
    std::vector<PracticeSession> sessions (std::optional<Date> since = std::nullopt) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
} // namespace gc
