import AVFoundation
import Foundation
import Testing
@testable import GuitarCompanionCore

private func rms(_ buffer: AVAudioPCMBuffer) -> Float {
    let n = Int(buffer.frameLength)
    guard n > 0 else { return 0 }
    var sum: Float = 0
    for ch in 0..<Int(buffer.format.channelCount) {
        for i in 0..<n { sum += buffer.floatChannelData![ch][i] * buffer.floatChannelData![ch][i] }
    }
    return (sum / Float(n * Int(buffer.format.channelCount))).squareRoot()
}

/// A tone with a non-periodic envelope so that any misalignment between stems is audible.
private func signal(_ i: Int, _ sr: Double) -> Float {
    let t = Float(i) / Float(sr)
    return 0.3 * sin(2 * .pi * 220 * t) * (0.5 + 0.5 * sin(2 * .pi * 1.3 * t))
}

@MainActor
@Suite struct MultitrackPlayerTests {
    /// vocals = s(t), instrumental = -s(t): perfectly aligned playback sums to silence.
    func makeCancellingStems(_ dir: URL) throws -> [StemKind: URL] {
        let a = dir.appendingPathComponent("vocals.wav"), b = dir.appendingPathComponent("instrumental.wav")
        try writeTone(to: a, seconds: 2, generator: signal)
        try writeTone(to: b, seconds: 2) { -signal($0, $1) }
        return [.vocals: a, .instrumental: b]
    }

    @Test func stemsPlaySampleAligned() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let player = try MultitrackPlayer(offlineRendering: true)
        try player.load(stems: try makeCancellingStems(dir))
        player.play()
        let out = try player.renderOffline(seconds: 1)
        #expect(rms(out) < 1e-5)
    }

    @Test func stemsStayAlignedAfterSeekingDuringPlayback() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let player = try MultitrackPlayer(offlineRendering: true)
        try player.load(stems: try makeCancellingStems(dir))
        player.play()
        _ = try player.renderOffline(seconds: 0.3)
        player.seek(to: 1.1137)
        let out = try player.renderOffline(seconds: 0.5)
        #expect(rms(out) < 1e-5)
    }

    @Test func stemsStayAlignedAfterPauseAndResume() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let player = try MultitrackPlayer(offlineRendering: true)
        try player.load(stems: try makeCancellingStems(dir))
        player.play()
        _ = try player.renderOffline(seconds: 0.25)
        player.pause()
        player.play()
        let out = try player.renderOffline(seconds: 0.5)
        #expect(rms(out) < 1e-5)
    }

    @Test func mutingOneStemBreaksTheCancellation() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let player = try MultitrackPlayer(offlineRendering: true)
        try player.load(stems: try makeCancellingStems(dir))
        var mixer = MixerState(stems: [.vocals, .instrumental])
        mixer[.instrumental].isMuted = true
        player.apply(mixer)
        player.play()
        let out = try player.renderOffline(seconds: 1)
        #expect(rms(out) > 0.05)
    }

    @Test func soloAndVolumeAreApplied() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let player = try MultitrackPlayer(offlineRendering: true)
        try player.load(stems: try makeCancellingStems(dir))
        var mixer = MixerState(stems: [.vocals, .instrumental])
        mixer[.vocals].isSoloed = true
        player.apply(mixer)
        player.play()
        let full = rms(try player.renderOffline(seconds: 1))
        mixer[.vocals].volume = 0.5
        player.apply(mixer)
        player.seek(to: 0)
        let half = rms(try player.renderOffline(seconds: 1))
        #expect(abs(half / full - 0.5) < 0.02)
    }

    /// The clip-protection limiter must not "pump": a stem whose level alternates
    /// between loud (but below full scale) and quiet passages plays back at unity gain.
    @Test func playbackGainIsConstantBelowFullScale() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let segment = 0.5, levels: [Float] = [0.9, 0.1, 0.7, 0.05, 0.9, 0.2]
        let url = dir.appendingPathComponent("vocals.wav")
        try writeTone(to: url, seconds: segment * Double(levels.count)) { i, sr in
            let t = Double(i) / sr
            return levels[min(Int(t / segment), levels.count - 1)] * sin(Float(2 * .pi * 440 * t))
        }
        let player = try MultitrackPlayer(offlineRendering: true)
        try player.load(stems: [.vocals: url])
        player.play()
        let out = try player.renderOffline(seconds: segment * Double(levels.count))
        let sr = out.format.sampleRate
        var gains: [Double] = []
        for (k, level) in levels.enumerated() {
            // Middle half of each segment, clear of transitions and latency.
            let from = Int((Double(k) + 0.25) * segment * sr), to = Int((Double(k) + 0.75) * segment * sr)
            var sum: Float = 0
            for i in from..<to { sum += out.floatChannelData![0][i] * out.floatChannelData![0][i] }
            let measured = (sum / Float(to - from)).squareRoot()
            gains.append(20 * log10(Double(measured) / (Double(level) / 2.0.squareRoot())))
        }
        #expect(gains.allSatisfy { abs($0) < 0.5 }, "segment gains (dB): \(gains)")
    }

    @Test func replacingAStemKeepsPositionAndAlignment() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let stems = try makeCancellingStems(dir)
        let copy = dir.appendingPathComponent("vocals-copy.wav")
        try FileManager.default.copyItem(at: stems[.vocals]!, to: copy)
        let player = try MultitrackPlayer(offlineRendering: true)
        try player.load(stems: stems)
        player.play()
        _ = try player.renderOffline(seconds: 0.4)
        let before = player.currentTime
        try player.replaceStems([.vocals: copy, .instrumental: stems[.instrumental]!])
        #expect(player.isPlaying)
        #expect(abs(player.currentTime - before) < 0.01)
        // Still sample-aligned with the instrumental: the two cancel out.
        #expect(rms(try player.renderOffline(seconds: 0.5)) < 1e-5)
    }

    @Test func replacingAStemRejectsAMismatchedFile() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let player = try MultitrackPlayer(offlineRendering: true)
        try player.load(stems: try makeCancellingStems(dir))
        let short = dir.appendingPathComponent("short.wav")
        try writeTone(to: short, seconds: 1)
        #expect(throws: PlayerError.self) { try player.replaceStem(.vocals, with: short) }
        #expect(throws: PlayerError.self) { try player.replaceStem(.guitar, with: short) }
    }

    @Test func reportsDurationAndCurrentTime() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let player = try MultitrackPlayer(offlineRendering: true)
        try player.load(stems: try makeCancellingStems(dir))
        #expect(abs(player.duration - 2) < 0.001)
        player.seek(to: 0.5)
        player.play()
        _ = try player.renderOffline(seconds: 0.25)
        #expect(abs(player.currentTime - 0.75) < 0.01)
    }

    @Test func playbackStopsAtTheEnd() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let player = try MultitrackPlayer(offlineRendering: true)
        try player.load(stems: try makeCancellingStems(dir))
        player.seek(to: 1.9)
        player.play()
        _ = try player.renderOffline(seconds: 0.3)
        #expect(player.currentTime <= player.duration)
        #expect(player.currentTime > 1.95)
    }

    @Test func rejectsStemsWithDifferentLengths() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let a = dir.appendingPathComponent("a.wav"), b = dir.appendingPathComponent("b.wav")
        try writeTone(to: a, seconds: 1)
        try writeTone(to: b, seconds: 1.5)
        let player = try MultitrackPlayer(offlineRendering: true)
        #expect(throws: PlayerError.self) { try player.load(stems: [.vocals: a, .instrumental: b]) }
    }
}
