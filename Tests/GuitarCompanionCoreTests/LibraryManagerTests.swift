import Foundation
import Testing
@testable import GuitarCompanionCore

@Suite struct LibraryManagerTests {
    func setUp() async throws -> (URL, AppPaths, LibraryStore, LibraryManager, Song, URL) {
        let root = try makeTempDir()
        let paths = AppPaths(root: root.appendingPathComponent("lib"))
        try paths.createDirectories()
        let original = root.appendingPathComponent("original.wav")
        try writeTone(to: original)
        let store = try LibraryStore(databaseURL: paths.database)
        var song = try await AudioImporter(paths: paths).importFile(at: original)
        let stemDir = paths.songDirectory(for: song.id).appendingPathComponent("stems/job")
        try FileManager.default.createDirectory(at: stemDir, withIntermediateDirectories: true)
        try writeTone(to: stemDir.appendingPathComponent("vocals.wav"))
        song.stems = [.vocals: "stems/job/vocals.wav"]
        song.mixer = MixerState(stems: [.vocals])
        try store.upsert(song)
        return (root, paths, store, LibraryManager(store: store, paths: paths), song, original)
    }

    @Test func deletingASongRemovesManagedFilesButNeverTheOriginal() async throws {
        let (root, paths, store, manager, song, original) = try await setUp()
        defer { try? FileManager.default.removeItem(at: root) }
        try manager.delete(song)
        #expect(try store.allSongs().isEmpty)
        #expect(!FileManager.default.fileExists(atPath: paths.songDirectory(for: song.id).path))
        #expect(FileManager.default.fileExists(atPath: original.path))
    }

    @Test func deletingStemsKeepsTheSong() async throws {
        let (root, paths, store, manager, song, _) = try await setUp()
        defer { try? FileManager.default.removeItem(at: root) }
        let updated = try manager.deleteStems(of: song)
        #expect(updated.stems.isEmpty && updated.mixer == nil && updated.separation == nil)
        #expect(try store.allSongs() == [updated])
        let dir = paths.songDirectory(for: song.id)
        #expect(!FileManager.default.fileExists(atPath: dir.appendingPathComponent("stems").path))
        #expect(FileManager.default.fileExists(atPath: dir.appendingPathComponent(song.sourceFileName).path))
    }

    @Test func resolvesStemURLsInsideTheSongDirectory() async throws {
        let (root, paths, _, manager, song, _) = try await setUp()
        defer { try? FileManager.default.removeItem(at: root) }
        #expect(manager.stemURLs(for: song) == [.vocals: paths.songDirectory(for: song.id).appendingPathComponent("stems/job/vocals.wav")])
    }

    @Test func refusesStemPathsThatEscapeTheSongDirectory() async throws {
        let (root, _, _, manager, song, _) = try await setUp()
        defer { try? FileManager.default.removeItem(at: root) }
        var tampered = song
        tampered.stems = [.vocals: "../../../etc/passwd"]
        #expect(manager.stemURLs(for: tampered).isEmpty)
    }
}
