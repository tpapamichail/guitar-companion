import AVFoundation
import Foundation
import Testing
@testable import GuitarCompanionCore

/// Times (s) where the signal's 5 ms RMS first rises above `threshold` after silence.
private func onsets(_ b: AVAudioPCMBuffer, threshold: Float = 0.05) -> [Double] {
    let x = b.floatChannelData![0], sr = b.format.sampleRate
    let win = Int(0.005 * sr)
    var result: [Double] = [], active = false
    var i = 0
    while i + win < Int(b.frameLength) {
        var sum: Float = 0
        for j in i..<(i + win) { sum += x[j] * x[j] }
        let loud = (sum / Float(win)).squareRoot() > threshold
        if loud && !active { result.append(Double(i) / sr) }
        active = loud
        i += win
    }
    return result
}

@Suite struct ClickTrackTests {
    @Test func writesClicksOnTheBeatGrid() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let url = dir.appendingPathComponent("click.wav")
        try ClickTrack.write(to: url, beats: [0.25, 0.75, 1.25], downbeats: [0], frames: 88_200, sampleRate: 44_100)
        let file = try AVAudioFile(forReading: url)
        #expect(file.length == 88_200)
        let b = AVAudioPCMBuffer(pcmFormat: file.processingFormat, frameCapacity: 88_200)!
        try file.read(into: b)
        let found = onsets(b)
        #expect(found.count == 3)
        for (a, e) in zip(found, [0.25, 0.75, 1.25]) { #expect(abs(a - e) < 0.006) }
    }
}

@MainActor
@Suite struct MetronomePlaybackTests {
    func player(_ dir: URL, stemTone: Bool) throws -> MultitrackPlayer {
        let stem = dir.appendingPathComponent("guitar.wav")
        try writeTone(to: stem, seconds: 4) { i, sr in stemTone ? 0.3 * sin(2 * .pi * 220 * Float(i) / Float(sr)) : 0 }
        let click = dir.appendingPathComponent("click.wav")
        try ClickTrack.write(to: click, beats: Array(stride(from: 0.25, to: 4, by: 0.5)), downbeats: [0],
                             frames: 4 * 44_100, sampleRate: 44_100)
        let p = try MultitrackPlayer(offlineRendering: true)
        try p.load(stems: [.guitar: stem])
        try p.setClickTrack(click)
        return p
    }

    @Test func metronomeClicksStayOnTheGridAfterASeek() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let p = try player(dir, stemTone: false)
        p.metronomeEnabled = true
        p.seek(to: 1.0)
        p.play()
        let found = onsets(try p.renderOffline(seconds: 1.3))
        // Beats at 1.25, 1.75 and 2.25 s → 0.25, 0.75 and 1.25 s into the render.
        #expect(found.count == 3)
        for (a, e) in zip(found, [0.25, 0.75, 1.25]) { #expect(abs(a - e) < 0.02, "onset \(a)") }
    }

    @Test func disabledMetronomeIsSilent() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let p = try player(dir, stemTone: false)
        p.metronomeEnabled = false
        p.play()
        #expect(onsets(try p.renderOffline(seconds: 1.5)).isEmpty)
    }

    @Test func countInPlaysBeatsBeforeTheSongStarts() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let p = try player(dir, stemTone: true)
        p.metronomeEnabled = false
        p.countIn = CountIn(beats: 4, bpm: 120)
        p.seek(to: 1.0)
        p.play()
        let first = try p.renderOffline(seconds: 1.0)
        #expect(abs(p.currentTime - 1.0) < 0.001)           // still counting in
        #expect(onsets(first, threshold: 0.05).count == 2)   // clicks at 0 and 0.5 s
        _ = try p.renderOffline(seconds: 1.5)
        #expect(abs(p.currentTime - 1.5) < 0.02)             // song started at 2.0 s
    }

    @Test func songAudioStartsExactlyAfterTheCountIn() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let p = try player(dir, stemTone: true)
        p.metronomeEnabled = false
        p.clickVolume = 0                                    // only the stem is audible
        p.countIn = CountIn(beats: 2, bpm: 120)
        p.play()
        let out = try p.renderOffline(seconds: 2)
        #expect(abs((onsets(out, threshold: 0.1).first ?? -1) - 1.0) < 0.02)
    }
}
