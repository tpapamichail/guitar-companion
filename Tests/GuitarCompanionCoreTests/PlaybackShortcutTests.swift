import Foundation
import Testing

/// Opt in with GC_SHORTCUT_TEST=1 on a Mac with a graphical session.
@Suite(.enabled(if: ProcessInfo.processInfo.environment["GC_SHORTCUT_TEST"] == "1"))
final class PlaybackShortcutTests {
    @Test(.serialized, arguments: ["en", "el"])
    func playbackShortcutsAndSongListSelection(language: String) async throws {
        let root = try makeTempDir()
        defer { try? FileManager.default.removeItem(at: root) }
        let audio = root.appendingPathComponent("silent.wav")
        try writeTone(to: audio, seconds: 12) { _, _ in 0 }
        let app = Process()
        app.executableURL = Bundle(for: PlaybackShortcutTests.self).bundleURL
            .deletingLastPathComponent().appendingPathComponent("GuitarCompanion")
        app.arguments = ["-GCDebugRoot", root.path, "-GCDebugShortcutTest", audio.path,
                         "-appLanguage", language, "-ApplePersistenceIgnoreState", "YES"]
        try app.run()
        defer { if app.isRunning { app.terminate() } }
        for _ in 0..<200 where app.isRunning { try await Task.sleep(for: .milliseconds(100)) }
        try #require(!app.isRunning)
        #expect(app.terminationStatus == 0)
        let failures = try String(contentsOf: root.appendingPathComponent("shortcuts.txt"), encoding: .utf8)
        #expect(failures.isEmpty, "\(failures)")
    }
}
