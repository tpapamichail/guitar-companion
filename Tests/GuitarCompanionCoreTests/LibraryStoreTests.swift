import Foundation
import Testing
@testable import GuitarCompanionCore

@Suite struct LibraryStoreTests {
    @Test func savedSongSurvivesReopeningTheDatabase() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let db = dir.appendingPathComponent("library.sqlite")
        var song = sampleSong()
        song.stems = [.vocals: "stems/a/vocals.wav", .instrumental: "stems/a/instrumental.wav"]
        song.mixer = MixerState(stems: [.vocals, .instrumental])
        song.mixer![.vocals].volume = 0.3
        song.separation = SeparationRecord(modelID: "zfturbo-vocals-v1", modelName: "ZF", quality: .balanced,
                                           date: Date(timeIntervalSince1970: 5), elapsedSeconds: 3.2)
        do {
            let store = try LibraryStore(databaseURL: db)
            try store.upsert(song)
        }
        let reopened = try LibraryStore(databaseURL: db)
        #expect(try reopened.allSongs() == [song])
    }

    @Test func upsertReplacesExistingSong() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let store = try LibraryStore(databaseURL: dir.appendingPathComponent("l.sqlite"))
        var song = sampleSong()
        try store.upsert(song)
        song.isFavorite = true
        try store.upsert(song)
        #expect(try store.allSongs() == [song])
    }

    @Test func songsAreListedNewestFirst() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let store = try LibraryStore(databaseURL: dir.appendingPathComponent("l.sqlite"))
        let old = sampleSong(title: "Old", imported: Date(timeIntervalSince1970: 1))
        let new = sampleSong(title: "New", imported: Date(timeIntervalSince1970: 2))
        try store.upsert(old)
        try store.upsert(new)
        #expect(try store.allSongs().map(\.title) == ["New", "Old"])
    }

    @Test func deleteRemovesSong() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let store = try LibraryStore(databaseURL: dir.appendingPathComponent("l.sqlite"))
        let song = sampleSong()
        try store.upsert(song)
        try store.delete(id: song.id)
        #expect(try store.allSongs().isEmpty)
    }

    @Test func titleWithQuotesIsStoredSafely() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let store = try LibraryStore(databaseURL: dir.appendingPathComponent("l.sqlite"))
        let song = sampleSong(title: "Don't'); DROP TABLE songs;--")
        try store.upsert(song)
        #expect(try store.allSongs().first?.title == song.title)
    }
}

@Suite struct AppPathsTests {
    @Test func layoutIsRootedAtTheGivenDirectory() throws {
        let root = try makeTempDir(); defer { try? FileManager.default.removeItem(at: root) }
        let paths = AppPaths(root: root)
        try paths.createDirectories()
        let id = UUID()
        #expect(paths.database == root.appendingPathComponent("library.sqlite"))
        #expect(paths.models.lastPathComponent == "Models")
        #expect(paths.songDirectory(for: id) == root.appendingPathComponent("Songs/\(id.uuidString)", isDirectory: true))
        #expect(FileManager.default.fileExists(atPath: paths.songs.path))
        #expect(FileManager.default.fileExists(atPath: paths.models.path))
    }
}
