import AVFoundation
import Foundation
import Testing
@testable import GuitarCompanionCore

/// Real pipeline on Apple Silicon. Enable with:
///   GC_WORKER_PYTHON=$PWD/worker/.venv/bin/python GC_INTEGRATION=1 scripts/test.sh --filter EndToEnd
/// Optionally GC_TEST_MODEL_DIR=<dir with cached models> to avoid re-downloading.
@MainActor
@Suite(.enabled(if: ProcessInfo.processInfo.environment["GC_INTEGRATION"] == "1"), .timeLimit(.minutes(10)))
struct EndToEndMLXTests {
    @Test func importSeparatePlayAndExportVocals() async throws {
        let env = ProcessInfo.processInfo.environment
        let root = try makeTempDir(); defer { try? FileManager.default.removeItem(at: root) }
        let paths = AppPaths(root: root)
        try paths.createDirectories()
        if let cached = env["GC_TEST_MODEL_DIR"] {
            try FileManager.default.removeItem(at: paths.models)
            try FileManager.default.createSymbolicLink(at: paths.models, withDestinationURL: URL(fileURLWithPath: cached))
        }
        let source = root.appendingPathComponent("Synthetic Song.wav")
        try writeTone(to: source, seconds: 20) { i, sr in
            let t = Float(i) / Float(sr)
            return 0.25 * sin(2 * .pi * 196 * t) + 0.15 * sin(2 * .pi * 523 * t) * (t.truncatingRemainder(dividingBy: 1) < 0.5 ? 1 : 0)
        }

        // 1-2. import
        let store = try LibraryStore(databaseURL: paths.database)
        var song = try await AudioImporter(paths: paths).importFile(at: source)
        try store.upsert(song)

        // 3-4. select model, separate on the GPU
        let launch = try #require(WorkerLocator.launch(paths: paths, environment: env, info: nil))
        let client = WorkerClient(launch: launch)
        let info = try await client.hello()
        #expect(info.device.hasPrefix("gpu"))
        let model = try #require(try await client.listModels().first { $0.mode == .vocals })
        let started = Date()
        song = try await SeparationService(client: client, store: store, paths: paths)
            .separate(song: song, model: model, quality: .balanced) { _ in }
        let elapsed = Date().timeIntervalSince(started)
        print("E2E separation of 20 s audio took \(String(format: "%.2f", elapsed)) s on \(info.device)")
        await client.shutdown()

        // 5-7. synchronized playback with mixer
        let dir = paths.songDirectory(for: song.id)
        let stems = song.stems.mapValues { dir.appendingPathComponent($0) }
        let player = try MultitrackPlayer(offlineRendering: true)
        try player.load(stems: stems)
        #expect(abs(player.duration - 20) < 0.01)
        var mixer = try #require(song.mixer)
        mixer[.instrumental].isMuted = true
        player.apply(mixer)
        player.play()
        _ = try player.renderOffline(seconds: 1)
        #expect(abs(player.currentTime - 1) < 0.02)

        // 8-9. persisted and reloadable
        let reopened = try LibraryStore(databaseURL: paths.database)
        #expect(try reopened.allSongs() == [song])

        // 10. export isolated vocals
        let out = root.appendingPathComponent("vocals-export.wav")
        try MixdownExporter.export(stems: stems, mixer: mixer, to: out, format: .wav)
        #expect(try AVAudioFile(forReading: out).length == AVAudioFile(forReading: stems[.vocals]!).length)
    }
}
