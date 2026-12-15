import AVFoundation
import Foundation
import Testing
@testable import GuitarCompanionCore

/// Uses the real output device; skipped when none can start.
@MainActor
@Suite(.serialized) struct RealtimeClockTests {
    @Test func outputDeviceChangeResumesFromTheSamePosition() async throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let url = dir.appendingPathComponent("tone.wav")
        try writeTone(to: url, seconds: 5) { _, _ in 0 }   // silent: no sound during tests
        let player = try MultitrackPlayer()
        do { try player.load(stems: [.guitar: url]) } catch { return }   // no output device
        player.play()
        try await Task.sleep(for: .milliseconds(700))
        let before = player.currentTime
        #expect(before > 0.4)
        // The engine has already stopped when the system reports a configuration change.
        player.simulateConfigurationChange()
        try await Task.sleep(for: .milliseconds(300))
        #expect(player.isPlaying)
        #expect(player.currentTime >= before, "jumped back to \(player.currentTime) from \(before)")
        player.stop()
    }
}
