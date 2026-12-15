import Foundation

/// File-level library operations. Only files inside the managed song
/// directory are ever deleted; the user's original audio is never touched.
public struct LibraryManager: Sendable {
    public let store: LibraryStore
    public let paths: AppPaths

    public init(store: LibraryStore, paths: AppPaths) {
        self.store = store
        self.paths = paths
    }

    public func delete(_ song: Song) throws {
        // Reject stale confirmations if a take was saved while the dialog was open.
        if let latest = try store.allSongs().first(where: { $0.id == song.id }), latest.takes != song.takes {
            throw CocoaError(.fileWriteFileExists)
        }
        try store.delete(id: song.id)
        let directory = paths.songDirectory(for: song.id)
        if FileManager.default.fileExists(atPath: directory.path) {
            try FileManager.default.removeItem(at: directory)
        }
    }

    public func deleteStems(of song: Song) throws -> Song {
        var updated = song
        updated.stems = [:]
        updated.mixer = nil
        updated.separation = nil
        try store.upsert(updated)
        let stems = paths.songDirectory(for: song.id).appendingPathComponent("stems", isDirectory: true)
        if FileManager.default.fileExists(atPath: stems.path) {
            try FileManager.default.removeItem(at: stems)
        }
        return updated
    }

    public func sourceURL(for song: Song) -> URL? {
        resolve(song.sourceFileName, in: song)
    }

    public func artworkURL(for song: Song) -> URL? {
        song.artworkFileName.flatMap { resolve($0, in: song) }
    }

    /// Stores `jpeg` as the song's cover art, replacing any previous artwork file.
    public func setArtwork(_ jpeg: Data, for song: Song) throws -> Song {
        let name = "artwork.jpg"
        let directory = paths.songDirectory(for: song.id)
        try FileManager.default.createDirectory(at: directory, withIntermediateDirectories: true)
        try jpeg.write(to: directory.appendingPathComponent(name), options: .atomic)
        if let old = song.artworkFileName, old != name, let url = resolve(old, in: song),
           FileManager.default.fileExists(atPath: url.path) {
            try? FileManager.default.removeItem(at: url)
        }
        var updated = song
        updated.artworkFileName = name
        try store.upsert(updated)
        return updated
    }

    /// A leveled copy of the vocals stem (see `VocalLeveler`), rendered on first
    /// use next to the stem so that deleting the stems removes it too.
    public func leveledVocals(for song: Song) async throws -> URL {
        guard let vocals = stemURLs(for: song)[.vocals] else {
            throw PlayerError.mismatchedStems("\(song.title) has no vocals stem")
        }
        let url = vocals.deletingLastPathComponent().appendingPathComponent("vocals.leveled.wav")
        if FileManager.default.fileExists(atPath: url.path) { return url }
        try await Task.detached(priority: .userInitiated) {
            let partial = url.deletingLastPathComponent().appendingPathComponent(".vocals.leveled.partial.wav")
            try? FileManager.default.removeItem(at: partial)
            try VocalLeveler.render(vocals, to: partial)
            try FileManager.default.moveItem(at: partial, to: url)
        }.value
        return url
    }

    public func stemURLs(for song: Song) -> [StemKind: URL] {
        song.stems.compactMapValues { resolve($0, in: song) }
    }

    // MARK: - Takes

    public func relativeTakePath(_ id: UUID) -> String { "takes/\(id.uuidString).wav" }

    /// Where a new take is written; creates the takes folder.
    public func newTakeURL(for song: Song, id: UUID) throws -> URL {
        let url = paths.songDirectory(for: song.id).appendingPathComponent(relativeTakePath(id))
        try FileManager.default.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
        return url
    }

    /// Existing take files, keyed by take.
    public func takeURLs(for song: Song) -> [UUID: URL] {
        var result: [UUID: URL] = [:]
        for take in song.takes {
            if let url = resolve(take.fileName, in: song), FileManager.default.fileExists(atPath: url.path) {
                result[take.id] = url
            }
        }
        return result
    }

    /// Copy the complete set before authorizing removal. Never reuse an existing
    /// directory or place the backup under a managed song that might be deleted.
    public func backupTakes(of song: Song, in parent: URL) throws -> URL {
        let fm = FileManager.default
        var relationship = FileManager.URLRelationship.other
        try fm.getRelationship(&relationship, ofDirectoryAt: paths.songs,
                               toItemAt: parent.resolvingSymlinksInPath())
        guard relationship == .other, !song.takes.isEmpty else { throw CocoaError(.fileWriteInvalidFileName) }
        let files = takeURLs(for: song)
        let sources = try song.takes.map { take -> URL in
            guard let url = files[take.id],
                  try url.resourceValues(forKeys: [.isRegularFileKey]).isRegularFile == true else {
                throw CocoaError(.fileReadNoSuchFile)
            }
            return url
        }
        func safeName(_ text: String) -> String {
            String(text.prefix(48)).components(separatedBy: CharacterSet(charactersIn: "/:").union(.controlCharacters))
                .joined(separator: "-")
        }
        let folder = parent.appendingPathComponent("Takes - \(safeName(song.title)) - \(UUID().uuidString.prefix(8))",
                                                   isDirectory: true)
        try fm.createDirectory(at: folder, withIntermediateDirectories: false)
        for (index, file) in sources.enumerated() {
            let name = "\(index + 1) - \(safeName(song.takes[index].name)).wav"
            try fm.copyItem(at: file, to: folder.appendingPathComponent(name))
        }
        return folder
    }

    /// Removes a take from the song and deletes its file (only inside the song directory).
    public func deleteTake(_ take: Take, from song: Song) throws -> Song {
        var updated = song
        updated.takes.removeAll { $0.id == take.id }
        try store.upsert(updated)
        if let url = resolve(take.fileName, in: song), FileManager.default.fileExists(atPath: url.path) {
            try FileManager.default.removeItem(at: url)
        }
        return updated
    }

    /// Resolves a stored relative path, rejecting anything outside the song directory.
    private func resolve(_ relative: String, in song: Song) -> URL? {
        let directory = paths.songDirectory(for: song.id).standardizedFileURL
        let url = directory.appendingPathComponent(relative).standardizedFileURL
        return url.path.hasPrefix(directory.path + "/") ? url : nil
    }
}
