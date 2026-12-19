#include "gc/library/LibraryManager.h"

#include "gc/support/TextFold.h"

#include <algorithm>
#include <filesystem>
#include <string_view>
#include <system_error>
#include <vector>

namespace gc
{
namespace
{
namespace fs = std::filesystem;

fs::path toPath (const juce::File& file)
{
    const auto utf8 = file.getFullPathName().toStdString();
    return fs::path (std::u8string (utf8.begin(), utf8.end()));
}

/** `path` with every symbolic link resolved (missing tail components kept), or empty on error. */
fs::path canonicalPath (const fs::path& path)
{
    std::error_code error;
    auto result = fs::weakly_canonical (path, error);
    return error ? fs::path() : result.lexically_normal();
}

/** `inner` is `outer` or lies below it (both canonical). */
bool isWithinOrSame (const fs::path& inner, const fs::path& outer)
{
    if (inner.empty() || outer.empty())
        return false;
    const auto relative = inner.lexically_relative (outer);
    return ! relative.empty() && *relative.begin() != "..";
}

/** `inner` lies strictly below `outer` (both canonical). */
bool isStrictlyWithin (const fs::path& inner, const fs::path& outer)
{
    return isWithinOrSame (inner, outer) && inner.lexically_relative (outer) != ".";
}

/** The components of a stored relative path after resolving "." and "..", or
    nullopt when the path is absolute, uses Windows syntax or climbs out of its root. */
std::optional<std::vector<std::string>> normalisedComponents (std::string_view relative)
{
    // Stored paths always use "/". A backslash, a colon (drive letters, NTFS streams)
    // or a leading "/" (absolute, UNC) is never something the app wrote.
    if (relative.empty() || relative.front() == '/' || relative.find_first_of ("\\:") != std::string_view::npos)
        return std::nullopt;
    std::vector<std::string> components;
    std::size_t start = 0;
    while (start <= relative.size())
    {
        const auto end = std::min (relative.find ('/', start), relative.size());
        const auto component = relative.substr (start, end - start);
        if (component == "..")
        {
            if (components.empty())
                return std::nullopt;
            components.pop_back();
        }
        else if (! component.empty() && component != ".")
        {
            components.emplace_back (component);
        }
        start = end + 1;
    }
    if (components.empty())
        return std::nullopt;
    return components;
}

/** Swift `safeName`: at most 48 characters; "/", ":" and control characters become "-".
    The JUCE port also replaces "\" (a separator on Windows) and, on Windows, the other
    characters Windows forbids in file names. */
std::string safeName (const std::string& text)
{
    const auto prefix = text::prefixCharacters (text, 48);
    std::string result;
    result.reserve (prefix.size());
    for (std::size_t index = 0; index < prefix.size(); ++index)
    {
        const auto c = static_cast<unsigned char> (prefix[index]);
        bool replace = c < 0x20 || c == 0x7F || c == '/' || c == ':' || c == '\\';
#if JUCE_WINDOWS
        replace = replace || std::string_view ("*?\"<>|").find (static_cast<char> (c)) != std::string_view::npos;
#endif
        // C1 control characters U+0080–U+009F are encoded as C2 80 … C2 9F.
        if (c == 0xC2 && index + 1 < prefix.size())
        {
            const auto next = static_cast<unsigned char> (prefix[index + 1]);
            if (next >= 0x80 && next <= 0x9F)
            {
                result += '-';
                ++index;
                continue;
            }
        }
        if (replace)
            result += '-';
        else
            result += static_cast<char> (c);
    }
    return result;
}

void removeRecursively (const juce::File& file)
{
    // followSymlinks = false: a link is removed, never what it points to.
    if (file.exists() && ! file.deleteRecursively (false))
        throw LibraryError (LibraryError::Kind::fileSystem, "Cannot remove " + file.getFullPathName().toStdString());
}
} // namespace

LibraryError::LibraryError (Kind kind, const std::string& message) : std::runtime_error (message), errorKind (kind) {}

LibraryManager::LibraryManager (LibraryStore& store, AppPaths paths) : libraryStore (store), appPaths (std::move (paths)) {}

void LibraryManager::deleteSong (const Song& song)
{
    // Reject stale confirmations if a take was saved while the dialog was open.
    for (const auto& latest : libraryStore.allSongs())
        if (latest.id == song.id && latest.takes != song.takes)
            throw LibraryError (LibraryError::Kind::staleSong, "The song changed since it was read");
    libraryStore.deleteSong (song.id);
    removeRecursively (appPaths.songDirectory (song.id));
}

Song LibraryManager::deleteStems (const Song& song)
{
    auto updated = song;
    updated.stems.clear();
    updated.mixer.reset();
    updated.separation.reset();
    libraryStore.upsert (updated);
    removeRecursively (appPaths.songDirectory (song.id).getChildFile ("stems"));
    return updated;
}

std::optional<juce::File> LibraryManager::sourceFile (const Song& song) const { return resolve (song.sourceFileName, song); }

std::optional<juce::File> LibraryManager::artworkFile (const Song& song) const
{
    return song.artworkFileName.has_value() ? resolve (*song.artworkFileName, song) : std::nullopt;
}

Song LibraryManager::setArtwork (const juce::MemoryBlock& jpeg, const Song& song)
{
    const std::string name = "artwork.jpg";
    const auto directory = appPaths.songDirectory (song.id);
    const auto file = directory.getChildFile (name);
    // replaceWithData writes a temporary file and moves it into place.
    if (! directory.createDirectory().wasOk() || ! file.replaceWithData (jpeg.getData(), jpeg.getSize()))
        throw LibraryError (LibraryError::Kind::fileSystem, "Cannot write " + file.getFullPathName().toStdString());
    if (song.artworkFileName.has_value() && *song.artworkFileName != name)
        if (const auto old = resolve (*song.artworkFileName, song); old.has_value() && old->existsAsFile())
            old->deleteFile();
    auto updated = song;
    updated.artworkFileName = name;
    libraryStore.upsert (updated);
    return updated;
}

juce::File LibraryManager::leveledVocals (const Song& song, const VocalRenderer& render) const
{
    const auto stems = stemFiles (song);
    const auto vocals = stems.find (StemKind::vocals);
    if (vocals == stems.end())
        throw LibraryError (LibraryError::Kind::noVocals, song.title + " has no vocals stem");
    const auto file = vocals->second.getSiblingFile ("vocals.leveled.wav");
    if (file.exists())
        return file;
    const auto partial = vocals->second.getSiblingFile (".vocals.leveled.partial.wav");
    partial.deleteFile();
    try
    {
        render (vocals->second, partial);
    }
    catch (...)
    {
        partial.deleteFile();
        throw;
    }
    if (! partial.moveFileTo (file))
        throw LibraryError (LibraryError::Kind::fileSystem, "Cannot move " + partial.getFullPathName().toStdString());
    return file;
}

std::map<StemKind, juce::File> LibraryManager::stemFiles (const Song& song) const
{
    std::map<StemKind, juce::File> result;
    for (const auto& [kind, relative] : song.stems)
        if (auto file = resolve (relative, song))
            result.emplace (kind, *file);
    return result;
}

std::string LibraryManager::relativeTakePath (const Uuid& id) { return "takes/" + id.upperString() + ".wav"; }

juce::File LibraryManager::newTakeFile (const Song& song, const Uuid& id) const
{
    const auto folder = appPaths.songDirectory (song.id).getChildFile ("takes");
    if (const auto result = folder.createDirectory(); result.failed())
        throw LibraryError (LibraryError::Kind::fileSystem, result.getErrorMessage().toStdString());
    return folder.getChildFile (juce::String (id.upperString()) + ".wav");
}

std::map<Uuid, juce::File> LibraryManager::takeFiles (const Song& song) const
{
    std::map<Uuid, juce::File> result;
    for (const auto& take : song.takes)
        if (auto file = resolve (take.fileName, song); file.has_value() && file->exists())
            result.emplace (take.id, *file);
    return result;
}

juce::File LibraryManager::backupTakes (const Song& song, const juce::File& parent) const
{
    // Copy the complete set before authorising removal. Never reuse an existing
    // directory or place the backup under a managed song that might be deleted.
    const auto parentPath = canonicalPath (toPath (parent));
    if (song.takes.empty() || parentPath.empty() || isWithinOrSame (parentPath, canonicalPath (toPath (appPaths.songs()))))
        throw LibraryError (LibraryError::Kind::invalidBackupLocation, "Choose a folder outside the library");
    const auto files = takeFiles (song);
    std::vector<juce::File> sources;
    for (const auto& take : song.takes)
    {
        const auto found = files.find (take.id);
        if (found == files.end() || ! found->second.existsAsFile())
            throw LibraryError (LibraryError::Kind::missingTakeFile, "Missing take file for " + take.name);
        sources.push_back (found->second);
    }
    const auto folder = parent.getChildFile (juce::String::fromUTF8 (
        ("Takes - " + safeName (song.title) + " - " + Uuid::random().upperString().substr (0, 8)).c_str()));
    std::error_code error;
    if (! fs::create_directory (toPath (folder), error) || error)
        throw LibraryError (LibraryError::Kind::fileSystem, "Cannot create " + folder.getFullPathName().toStdString());
    for (std::size_t index = 0; index < sources.size(); ++index)
    {
        const auto name = std::to_string (index + 1) + " - " + safeName (song.takes[index].name) + ".wav";
        const auto target = folder.getChildFile (juce::String::fromUTF8 (name.c_str()));
        if (! sources[index].copyFileTo (target))
            throw LibraryError (LibraryError::Kind::fileSystem, "Cannot copy to " + target.getFullPathName().toStdString());
    }
    return folder;
}

Song LibraryManager::deleteTake (const Take& take, const Song& song)
{
    auto updated = song;
    std::erase_if (updated.takes, [&take] (const Take& other) { return other.id == take.id; });
    libraryStore.upsert (updated);
    if (const auto file = resolve (take.fileName, song); file.has_value() && file->exists())
        file->deleteFile();
    return updated;
}

std::optional<juce::File> LibraryManager::resolve (const std::string& relative, const Song& song) const
{
    const auto components = normalisedComponents (relative);
    if (! components.has_value())
        return std::nullopt;
    const auto directory = appPaths.songDirectory (song.id);
    auto file = directory;
    for (const auto& component : *components)
        file = file.getChildFile (juce::String::fromUTF8 (component.c_str()));
    // Symbolic links (anywhere on the way) must not lead out of the song directory.
    if (! isStrictlyWithin (canonicalPath (toPath (file)), canonicalPath (toPath (directory))))
        return std::nullopt;
    return file;
}
} // namespace gc
