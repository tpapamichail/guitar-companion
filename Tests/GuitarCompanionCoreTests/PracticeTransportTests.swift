import AVFoundation
import Foundation
import Testing
@testable import GuitarCompanionCore

private func rms(_ b: AVAudioPCMBuffer, from: Int = 0) -> Float {
    let n = Int(b.frameLength)
    guard n > from else { return 0 }
    var sum: Float = 0
    for i in from..<n { sum += b.floatChannelData![0][i] * b.floatChannelData![0][i] }
    return (sum / Float(n - from)).squareRoot()
}

/// Dominant frequency estimated from positive-going zero crossings.
private func frequency(_ b: AVAudioPCMBuffer, sampleRate: Double, skip: Int) -> Double {
    let x = b.floatChannelData![0]
    var crossings = 0
    for i in (skip + 1)..<Int(b.frameLength) where x[i - 1] < 0 && x[i] >= 0 { crossings += 1 }
    return Double(crossings) / (Double(Int(b.frameLength) - skip) / sampleRate)
}

private func signal(_ i: Int, _ sr: Double) -> Float {
    let t = Float(i) / Float(sr)
    return 0.3 * sin(2 * .pi * 220 * t) * (0.5 + 0.5 * sin(2 * .pi * 1.3 * t))
}

@MainActor
@Suite struct PracticeTransportTests {
    func cancellingPlayer(_ dir: URL, seconds: Double = 4) throws -> MultitrackPlayer {
        let a = dir.appendingPathComponent("vocals.wav"), b = dir.appendingPathComponent("instrumental.wav")
        try writeTone(to: a, seconds: seconds, generator: signal)
        try writeTone(to: b, seconds: seconds) { -signal($0, $1) }
        let player = try MultitrackPlayer(offlineRendering: true)
        try player.load(stems: [.vocals: a, .instrumental: b])
        return player
    }

    func tonePlayer(_ dir: URL) throws -> MultitrackPlayer {
        let a = dir.appendingPathComponent("tone.wav")
        try writeTone(to: a, seconds: 4)  // 440 Hz
        let player = try MultitrackPlayer(offlineRendering: true)
        try player.load(stems: [.guitar: a])
        return player
    }

    @Test(arguments: [0.5, 0.75, 1.5])
    func speedChangesHowFastTheSongAdvances(rate: Double) throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let player = try tonePlayer(dir)
        player.rate = Float(rate)
        player.play()
        _ = try player.renderOffline(seconds: 1)
        #expect(abs(player.currentTime - rate) < 0.05)
    }

    @Test func speedChangeKeepsThePitch() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let player = try tonePlayer(dir)
        player.rate = 0.5
        player.play()
        let out = try player.renderOffline(seconds: 1.5)
        #expect(abs(frequency(out, sampleRate: 44_100, skip: 22_050) - 440) < 10)
    }

    @Test func pitchShiftByAnOctave() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let player = try tonePlayer(dir)
        player.pitchSemitones = 12
        player.play()
        let out = try player.renderOffline(seconds: 1.5)
        #expect(abs(frequency(out, sampleRate: 44_100, skip: 22_050) - 880) < 15)
        #expect(abs(player.currentTime - 1.5) < 0.05)  // tempo unchanged
    }

    @Test func rateAndPitchAreClampedToSupportedRanges() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let player = try tonePlayer(dir)
        player.rate = 3
        player.pitchSemitones = -40
        #expect(player.rate == 1.5)
        #expect(player.pitchSemitones == -12)
    }

    @Test func stemsStayAlignedWhileSlowedDown() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let player = try cancellingPlayer(dir)
        player.rate = 0.7
        player.play()
        _ = try player.renderOffline(seconds: 0.4)
        player.seek(to: 1.3)
        #expect(rms(try player.renderOffline(seconds: 0.8)) < 1e-4)
    }

    @Test func loopWrapsPlaybackBetweenAAndB() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let player = try cancellingPlayer(dir)
        player.loop = LoopRegion(start: 1.0, end: 1.5)
        player.seek(to: 1.0)
        player.play()
        _ = try player.renderOffline(seconds: 0.8)        // 1.0 → 1.5 → wrap → 1.3
        #expect(abs(player.currentTime - 1.3) < 0.02)
        _ = try player.renderOffline(seconds: 1.0)        // two more passes: 1.3 → … → 1.3
        #expect(abs(player.currentTime - 1.3) < 0.02)
    }

    @Test func stemsStayAlignedAcrossLoopBoundaries() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let player = try cancellingPlayer(dir)
        player.loop = LoopRegion(start: 0.5, end: 0.8)
        player.play()
        #expect(rms(try player.renderOffline(seconds: 2)) < 1e-4)
    }

    @Test func playingFromOutsideTheLoopJumpsToItsStart() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let player = try cancellingPlayer(dir)
        player.loop = LoopRegion(start: 2.0, end: 3.0)
        player.seek(to: 0.2)
        player.play()
        _ = try player.renderOffline(seconds: 0.25)
        #expect(abs(player.currentTime - 2.25) < 0.02)
    }

    @Test func clearingTheLoopContinuesToTheEnd() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let player = try cancellingPlayer(dir)
        player.loop = LoopRegion(start: 0.5, end: 1.0)
        player.seek(to: 0.5)
        player.play()
        _ = try player.renderOffline(seconds: 0.25)
        player.loop = nil
        _ = try player.renderOffline(seconds: 1.0)
        #expect(abs(player.currentTime - 1.75) < 0.02)
    }

    @Test func loopBoundaryIsCrossfadedWithoutAClick() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let a = dir.appendingPathComponent("bass.wav")
        // 50 Hz sine: at 1.505 s it peaks (0.5) while 1.0 s is a zero crossing,
        // so a hard cut at the loop boundary jumps by 0.5 in one sample.
        try writeTone(to: a, seconds: 4) { i, sr in 0.5 * sin(2 * .pi * 50 * Float(i) / Float(sr)) }
        let player = try MultitrackPlayer(offlineRendering: true)
        try player.load(stems: [.bass: a])
        player.loop = LoopRegion(start: 1.0, end: 1.505)
        player.seek(to: 1.0)
        player.play()
        let out = try player.renderOffline(seconds: 2.2)   // four wraps
        let x = out.floatChannelData![0]
        var maxStep: Float = 0
        for i in 2_000..<Int(out.frameLength) { maxStep = max(maxStep, abs(x[i] - x[i - 1])) }
        #expect(maxStep < 0.05, "largest sample step \(maxStep)")
    }

    @Test func invalidLoopsAreRejected() {
        #expect(LoopRegion(start: 2, end: 1) == nil)
        #expect(LoopRegion(start: 1, end: 1.1) == nil)   // shorter than minimum
        #expect(LoopRegion(start: 1, end: 2)?.duration == 1)
    }
}
