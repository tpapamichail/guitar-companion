import Foundation
import Testing
@testable import GuitarCompanionCore

private let okModel = SeparationModel(id: "ok", displayName: "OK", architecture: "Stub", mode: .vocals,
                                      stems: [.vocals, .instrumental], qualityTiers: [.balanced],
                                      approxDownloadMB: 1, licenseNote: "", isInstalled: true)

private struct Fixture {
    let root: URL, paths: AppPaths, store: LibraryStore, service: SeparationService, song: Song

    init() throws {
        root = try makeTempDir()
        paths = AppPaths(root: root)
        try paths.createDirectories()
        store = try LibraryStore(databaseURL: paths.database)
        service = SeparationService(client: stubClient(), store: store, paths: paths)
        var song = sampleSong()
        try FileManager.default.createDirectory(at: paths.songDirectory(for: song.id), withIntermediateDirectories: true)
        try writeTone(to: paths.songDirectory(for: song.id).appendingPathComponent("source.wav"))
        song.sourceFileName = "source.wav"
        try store.upsert(song)
        self.song = song
    }
}

@Suite(.timeLimit(.minutes(1))) struct SeparationServiceTests {
    @Test func successfulSeparationUpdatesSongAndLibrary() async throws {
        let f = try Fixture(); defer { try? FileManager.default.removeItem(at: f.root) }
        let updated = try await f.service.separate(song: f.song, model: okModel, quality: .balanced) { _ in }

        #expect(Set(updated.stems.keys) == [.vocals, .instrumental])
        let vocals = try #require(updated.stems[.vocals])
        #expect(vocals.hasPrefix("stems/"))
        #expect(FileManager.default.fileExists(atPath: f.paths.songDirectory(for: f.song.id).appendingPathComponent(vocals).path))
        #expect(updated.separation?.modelID == "ok")
        #expect(updated.separation?.quality == .balanced)
        #expect(updated.mixer?.stems == [.vocals, .instrumental])
        #expect(try f.store.allSongs() == [updated])
    }

    @Test func initialMixIsPersistedAndLatestSongInfoSurvives() async throws {
        let f = try Fixture(); defer { try? FileManager.default.removeItem(at: f.root) }
        var edited = f.song
        edited.title = "Renamed"
        try f.store.upsert(edited)
        let updated = try await f.service.separate(song: f.song, model: okModel, quality: .balanced,
                                                   initialPreset: .withoutVocals) { _ in }
        #expect(updated.title == "Renamed")
        #expect(updated.mixer?[.vocals].isMuted == true)
        #expect(updated.mixer?.stabilizeBacking == true)
        #expect(try f.store.allSongs() == [updated])
    }

    @Test func reprocessingReplacesPreviousStems() async throws {
        let f = try Fixture(); defer { try? FileManager.default.removeItem(at: f.root) }
        let first = try await f.service.separate(song: f.song, model: okModel, quality: .balanced) { _ in }
        let second = try await f.service.separate(song: first, model: okModel, quality: .max) { _ in }
        let dir = f.paths.songDirectory(for: f.song.id)
        #expect(!FileManager.default.fileExists(atPath: dir.appendingPathComponent(first.stems[.vocals]!).path))
        #expect(FileManager.default.fileExists(atPath: dir.appendingPathComponent(second.stems[.vocals]!).path))
        #expect(try FileManager.default.contentsOfDirectory(atPath: dir.appendingPathComponent("stems").path).count == 1)
    }

    @Test func failureLeavesSongUntouched() async throws {
        let f = try Fixture(); defer { try? FileManager.default.removeItem(at: f.root) }
        var failing = okModel; failing.id = "fail"
        await #expect(throws: WorkerClientError.worker(code: "separation_failed", message: "boom")) {
            try await f.service.separate(song: f.song, model: failing, quality: .balanced) { _ in }
        }
        #expect(try f.store.allSongs() == [f.song])
    }

    @Test func taskCancellationCancelsTheWorkerJob() async throws {
        let f = try Fixture(); defer { try? FileManager.default.removeItem(at: f.root) }
        var slow = okModel; slow.id = "slow"
        let progressed = AsyncStream<Void>.makeStream()
        let task = Task {
            try await f.service.separate(song: f.song, model: slow, quality: .balanced) { update in
                if case .progress = update { progressed.continuation.yield() }
            }
        }
        for await _ in progressed.stream { break }
        task.cancel()
        await #expect(throws: WorkerClientError.cancelled) { try await task.value }
        #expect(try f.store.allSongs() == [f.song])
    }
}
