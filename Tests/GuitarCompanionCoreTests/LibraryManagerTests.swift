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

    @Test func storesTakesInsideTheSongDirectory() async throws {
        let (root, paths, store, manager, song, _) = try await setUp()
        defer { try? FileManager.default.removeItem(at: root) }
        let id = UUID()
        let url = try manager.newTakeURL(for: song, id: id)
        #expect(url == paths.songDirectory(for: song.id).appendingPathComponent("takes/\(id.uuidString).wav"))
        #expect(FileManager.default.fileExists(atPath: url.deletingLastPathComponent().path))
        try writeTone(to: url)
        var updated = song
        let take = Take(id: id, name: "Take 1", fileName: manager.relativeTakePath(id), date: Date(), start: 0, end: 1, rate: 1)
        updated.takes = [take]
        try store.upsert(updated)
        #expect(manager.takeURLs(for: updated) == [id: url])

        let after = try manager.deleteTake(take, from: updated)
        #expect(after.takes.isEmpty)
        #expect(try store.allSongs().first?.takes.isEmpty == true)
        #expect(!FileManager.default.fileExists(atPath: url.path))
    }

    @Test func refusesTakePathsThatEscapeTheSongDirectory() async throws {
        let (root, _, _, manager, song, original) = try await setUp()
        defer { try? FileManager.default.removeItem(at: root) }
        var tampered = song
        let take = Take(id: UUID(), name: "x", fileName: "../../original.wav", date: Date(), start: 0, end: 1, rate: 1)
        tampered.takes = [take]
        #expect(manager.takeURLs(for: tampered).isEmpty)
        _ = try manager.deleteTake(take, from: tampered)
        #expect(FileManager.default.fileExists(atPath: original.path))
    }

    @Test func settingArtworkStoresItInTheSongFolder() async throws {
        let (root, paths, store, manager, song, _) = try await setUp()
        defer { try? FileManager.default.removeItem(at: root) }
        let jpeg = Data([0xFF, 0xD8, 0xFF, 0xE0])
        let updated = try manager.setArtwork(jpeg, for: song)
        #expect(updated.artworkFileName == "artwork.jpg")
        #expect(try store.allSongs() == [updated])
        let url = try #require(manager.artworkURL(for: updated))
        #expect(url.deletingLastPathComponent().standardizedFileURL == paths.songDirectory(for: song.id).standardizedFileURL)
        #expect(try Data(contentsOf: url) == jpeg)
    }

    @Test func settingArtworkReplacesThePreviousFile() async throws {
        let (root, paths, _, manager, song, _) = try await setUp()
        defer { try? FileManager.default.removeItem(at: root) }
        let dir = paths.songDirectory(for: song.id)
        var withPNG = song
        withPNG.artworkFileName = "artwork.png"
        try Data([1]).write(to: dir.appendingPathComponent("artwork.png"))
        let updated = try manager.setArtwork(Data([0xFF, 0xD8]), for: withPNG)
        #expect(updated.artworkFileName == "artwork.jpg")
        #expect(!FileManager.default.fileExists(atPath: dir.appendingPathComponent("artwork.png").path))
    }

    @Test func leveledVocalsAreRenderedOnceNextToTheVocalsStem() async throws {
        let (root, _, _, manager, song, _) = try await setUp()
        defer { try? FileManager.default.removeItem(at: root) }
        let vocals = try #require(manager.stemURLs(for: song)[.vocals])
        let original = try Data(contentsOf: vocals)
        let url = try await manager.leveledVocals(for: song)
        #expect(url.deletingLastPathComponent() == vocals.deletingLastPathComponent())
        #expect(url.lastPathComponent == "vocals.leveled.wav")
        #expect(FileManager.default.fileExists(atPath: url.path))
        #expect(try Data(contentsOf: vocals) == original)
        let created = try FileManager.default.attributesOfItem(atPath: url.path)[.modificationDate] as? Date
        _ = try await manager.leveledVocals(for: song)  // cached: not rendered again
        #expect(try FileManager.default.attributesOfItem(atPath: url.path)[.modificationDate] as? Date == created)
    }

    @Test func leveledVocalsNeedAVocalsStem() async throws {
        let (root, _, _, manager, song, _) = try await setUp()
        defer { try? FileManager.default.removeItem(at: root) }
        var noVocals = song
        noVocals.stems = [:]
        await #expect(throws: (any Error).self) { try await manager.leveledVocals(for: noVocals) }
    }

    @Test func deletingStemsAlsoRemovesLeveledVocals() async throws {
        let (root, _, _, manager, song, _) = try await setUp()
        defer { try? FileManager.default.removeItem(at: root) }
        let url = try await manager.leveledVocals(for: song)
        _ = try manager.deleteStems(of: song)
        #expect(!FileManager.default.fileExists(atPath: url.path))
    }
}
