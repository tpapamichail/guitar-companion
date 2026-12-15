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

    public func stemURLs(for song: Song) -> [StemKind: URL] {
        song.stems.compactMapValues { resolve($0, in: song) }
    }

    /// Resolves a stored relative path, rejecting anything outside the song directory.
    private func resolve(_ relative: String, in song: Song) -> URL? {
        let directory = paths.songDirectory(for: song.id).standardizedFileURL
        let url = directory.appendingPathComponent(relative).standardizedFileURL
        return url.path.hasPrefix(directory.path + "/") ? url : nil
    }
}
