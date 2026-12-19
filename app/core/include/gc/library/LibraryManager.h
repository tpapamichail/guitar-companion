#pragma once

#include "gc/domain/Song.h"
#include "gc/library/AppPaths.h"
#include "gc/library/LibraryStore.h"

#include <juce_core/juce_core.h>

#include <functional>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>

namespace gc
{
/** A library operation that was refused or failed. */
class LibraryError : public std::runtime_error
{
public:
    enum class Kind
    {
        /** The song changed (a take was saved) since the caller read it. */
        staleSong,
        /** Backups must go outside the managed Songs folder and need takes. */
        invalidBackupLocation,
        /** A take's file is missing or not a regular file. */
        missingTakeFile,
        /** The song has no vocals stem. */
        noVocals,
        /** A file could not be written, copied, moved or removed. */
        fileSystem
    };

    LibraryError (Kind kind, const std::string& message);
    Kind kind() const { return errorKind; }

private:
    Kind errorKind;
};

/** File-level library operations (port of the Swift `LibraryManager`).

    Only files inside the managed song directory (`Songs/<UPPER-UUID>/`) are ever
    deleted; the user's original audio is never touched. Relative paths stored in a
    song are resolved with an escape check that rejects `..` leaving the song
    directory, absolute paths, drive letters, backslashes and symbolic links that
    point outside the song directory.

    The store is referenced, not owned: it must outlive the manager.
*/
class LibraryManager
{
public:
    /** Renders `vocals` to `destination` (WP7 passes `VocalLeveler::render`). */
    using VocalRenderer = std::function<void (const juce::File& vocals, const juce::File& destination)>;

    LibraryManager (LibraryStore& store, AppPaths paths);

    LibraryStore& store() const { return libraryStore; }
    const AppPaths& paths() const { return appPaths; }

    /** Removes the song's row and its song directory.
        @throws LibraryError (staleSong) when the stored song's takes differ from `song`'s. */
    void deleteSong (const Song& song);

    /** Clears stems, mixer and separation, saves the song and removes its `stems/` folder. */
    Song deleteStems (const Song& song);

    std::optional<juce::File> sourceFile (const Song& song) const;
    std::optional<juce::File> artworkFile (const Song& song) const;

    /** Stores `jpeg` as `artwork.jpg` (atomically), removes a previous artwork file of
        another name and saves the song. */
    Song setArtwork (const juce::MemoryBlock& jpeg, const Song& song);

    /** A leveled copy of the vocals stem, rendered on first use next to the stem (via a
        `.vocals.leveled.partial.wav` that is renamed when complete) so that deleting the
        stems removes it too. Blocking; call it off the message thread.
        @throws LibraryError (noVocals) without a vocals stem; whatever `render` throws. */
    juce::File leveledVocals (const Song& song, const VocalRenderer& render) const;

    /** The song's stems that resolve inside its directory. */
    std::map<StemKind, juce::File> stemFiles (const Song& song) const;

    // Takes

    /** `takes/<UPPER-UUID>.wav`. */
    static std::string relativeTakePath (const Uuid& id);
    /** Where a new take is written; creates the takes folder. */
    juce::File newTakeFile (const Song& song, const Uuid& id) const;
    /** Existing take files, keyed by take id. */
    std::map<Uuid, juce::File> takeFiles (const Song& song) const;

    /** Copies every take into a new folder `Takes - <title> - <8 hex>` inside `parent`
        and returns it. Never reuses a folder and never writes under the Songs folder.
        @throws LibraryError (invalidBackupLocation, missingTakeFile, fileSystem). */
    juce::File backupTakes (const Song& song, const juce::File& parent) const;

    /** Removes the take from the song, saves it and deletes the take's file (only when
        it resolves inside the song directory). */
    Song deleteTake (const Take& take, const Song& song);

    /** Resolves a stored relative path, or nullopt when it would leave the song directory. */
    std::optional<juce::File> resolve (const std::string& relative, const Song& song) const;

private:
    LibraryStore& libraryStore;
    AppPaths appPaths;
};
} // namespace gc
