@preconcurrency import AVFoundation
import Foundation
import Testing
@testable import GuitarCompanionCore

/// First time (s) the 2 ms RMS of channel 0 exceeds `threshold`.
private func firstOnset(_ url: URL, threshold: Float = 0.05) throws -> Double? {
    let file = try AVAudioFile(forReading: url)
    let b = AVAudioPCMBuffer(pcmFormat: file.processingFormat, frameCapacity: AVAudioFrameCount(file.length))!
    try file.read(into: b)
    return firstOnset(b, threshold: threshold)
}

private func firstOnset(_ b: AVAudioPCMBuffer, threshold: Float = 0.05) -> Double? {
    let x = b.floatChannelData![0], sr = b.format.sampleRate, win = Int(0.002 * sr)
    var i = 0
    while i + win < Int(b.frameLength) {
        var sum: Float = 0
        for j in i..<(i + win) { sum += x[j] * x[j] }
        if (sum / Float(win)).squareRoot() > threshold { return Double(i) / sr }
        i += win
    }
    return nil
}

/// Mono raw capture with a 30 ms 440 Hz burst at `burstAt` seconds.
private func writeRaw(_ url: URL, seconds: Double, burstAt: Double, sampleRate: Double = 48_000) throws {
    let format = AVAudioFormat(standardFormatWithSampleRate: sampleRate, channels: 1)!
    let frames = AVAudioFrameCount(seconds * sampleRate)
    let b = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: frames)!
    b.frameLength = frames
    let start = Int(burstAt * sampleRate), end = start + Int(0.03 * sampleRate)
    for i in 0..<Int(frames) {
        b.floatChannelData![0][i] = (start..<end).contains(i) ? 0.6 * Float(sin(2 * .pi * 440 * Double(i) / sampleRate)) : 0
    }
    let file = try AVAudioFile(forWriting: url, settings: format.settings, commonFormat: .pcmFormatFloat32, interleaved: false)
    try file.write(from: b)
}

@Suite struct TakeRendererTests {
    @Test(arguments: [
        // (song start of the first raw sample, practice rate, burst in raw time, expected song time)
        (2.0, 1.0, 0.5, 2.5),
        (-0.3, 1.0, 0.5, 0.2),
        (2.0, 0.5, 1.0, 2.5),
        (1.0, 1.25, 0.8, 2.0),
    ])
    func placesTheTakeOnTheSongTimeline(start: Double, rate: Double, burst: Double, expected: Double) throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let raw = dir.appendingPathComponent("raw.caf"), out = dir.appendingPathComponent("take.wav")
        try writeRaw(raw, seconds: 2, burstAt: burst)
        let placed = try TakeRenderer.render(raw: raw, songStart: start, rate: Float(rate), pitchSemitones: 0,
                                             songFrames: 5 * 44_100, songSampleRate: 44_100, to: out)
        let file = try AVAudioFile(forReading: out)
        #expect(file.length == 5 * 44_100)
        #expect(file.processingFormat.sampleRate == 44_100)
        #expect(file.processingFormat.channelCount == 1)
        let onset = try #require(try firstOnset(out))
        #expect(abs(onset - expected) < 0.02, "onset \(onset)")
        #expect(abs(placed.lowerBound - max(0, start)) < 0.01)
        #expect(abs(placed.upperBound - min(5, start + 2 * rate)) < 0.02)
    }

    @Test func takeEntirelyOutsideTheSongIsRejected() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let raw = dir.appendingPathComponent("raw.caf")
        try writeRaw(raw, seconds: 1, burstAt: 0.5)
        #expect(throws: TakeError.outsideSong) {
            try TakeRenderer.render(raw: raw, songStart: 6, rate: 1, pitchSemitones: 0, songFrames: 5 * 44_100,
                                    songSampleRate: 44_100, to: dir.appendingPathComponent("t.wav"))
        }
    }
}

@Suite struct TakeRecorderTests {
    @Test func writesMonoAndRemembersTheFirstTimestamp() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let url = dir.appendingPathComponent("raw.caf")
        let recorder = try TakeRecorder(url: url, sampleRate: 48_000)
        let stereo = AVAudioFormat(standardFormatWithSampleRate: 48_000, channels: 2)!
        for n in 0..<3 {
            let b = AVAudioPCMBuffer(pcmFormat: stereo, frameCapacity: 1024)!
            b.frameLength = 1024
            for i in 0..<1024 { b.floatChannelData![0][i] = 0.2; b.floatChannelData![1][i] = 0.4 }
            recorder.append(b, at: AVAudioTime(hostTime: UInt64(1_000_000 + n * 1000)))
        }
        let raw = try recorder.finish()
        #expect(raw.firstHostTime == 1_000_000)
        #expect(raw.frames == 3 * 1024)
        let file = try AVAudioFile(forReading: url)
        #expect(file.processingFormat.channelCount == 1)
        #expect(file.length == 3 * 1024)
        let b = AVAudioPCMBuffer(pcmFormat: file.processingFormat, frameCapacity: 3072)!
        try file.read(into: b)
        #expect(abs(b.floatChannelData![0][100] - 0.3) < 1e-4)
    }

    @Test func emptyRecordingThrows() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let recorder = try TakeRecorder(url: dir.appendingPathComponent("raw.caf"), sampleRate: 48_000)
        #expect(throws: TakeError.empty) { try recorder.finish() }
    }
}

@MainActor
@Suite struct TakePlaybackTests {
    func player(_ dir: URL) throws -> (MultitrackPlayer, URL) {
        let stem = dir.appendingPathComponent("drums.wav")
        try writeTone(to: stem, seconds: 3) { _, _ in 0 }
        let take = dir.appendingPathComponent("take.wav")
        try writeTone(to: take, seconds: 3) { i, sr in
            (Int(1.0 * sr)..<Int(1.05 * sr)).contains(i) ? 0.5 * sin(2 * .pi * 440 * Float(i) / Float(sr)) : 0
        }
        let player = try MultitrackPlayer(offlineRendering: true)
        try player.load(stems: [.drums: stem])
        return (player, take)
    }

    @Test func playsATakeInTimeWithTheSong() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let (player, take) = try player(dir)
        let id = UUID()
        try player.setTakes([id: take])
        player.play()
        let out = try player.renderOffline(seconds: 1.5)
        let onset = try #require(firstOnset(out))
        #expect(abs(onset - 1.0) < 0.06, "onset \(onset)")
    }

    @Test func mutedTakeIsSilent() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let (player, take) = try player(dir)
        let id = UUID()
        try player.setTakes([id: take])
        player.setTakeVolumes([id: 0])
        player.play()
        let out = try player.renderOffline(seconds: 1.5)
        #expect(firstOnset(out) == nil)
    }

    @Test func rejectsATakeOfTheWrongLength() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let (player, _) = try player(dir)
        let short = dir.appendingPathComponent("short.wav")
        try writeTone(to: short, seconds: 1)
        #expect(throws: PlayerError.self) { try player.setTakes([UUID(): short]) }
    }

    @Test func mapsClockTimeToSongTime() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let (player, _) = try player(dir)
        #expect(player.songTime(atClock: 0) == nil)
        player.rate = 0.5
        player.countIn = CountIn(beats: 2, bpm: 120)
        player.play()
        _ = try player.renderOffline(seconds: 0.5)
        // Count-in lasts 1 s of song time = 2 s at half speed; song time is negative until then.
        #expect(abs(try #require(player.songTime(atClock: 0.5)) - -0.75) < 0.01)
        #expect(abs(try #require(player.songTime(atClock: 3)) - 0.5) < 0.01)
    }

    @Test func reportsLooping() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let (player, _) = try player(dir)
        #expect(!player.isLooping)
        player.loop = LoopRegion(start: 0.5, end: 1.5)
        player.play()
        #expect(player.isLooping)
    }
}

@Suite struct SongTakesTests {
    @Test func takesPersistAndOlderDocumentsDecode() throws {
        var song = sampleSong()
        let take = Take(id: UUID(), name: "Take 1", fileName: "takes/a.wav", date: Date(timeIntervalSince1970: 5),
                        start: 1, end: 3, rate: 0.75)
        song.takes = [take]
        let decoded = try JSONDecoder().decode(Song.self, from: JSONEncoder().encode(song))
        #expect(decoded.takes == [take])
        #expect(decoded.takes[0].volume == 1)
        #expect(!decoded.takes[0].isMuted)

        var json = try JSONSerialization.jsonObject(with: JSONEncoder().encode(sampleSong())) as! [String: Any]
        json.removeValue(forKey: "takes")
        let old = try JSONDecoder().decode(Song.self, from: JSONSerialization.data(withJSONObject: json))
        #expect(old.takes.isEmpty)
        #expect(song.nextTakeName(prefix: "Take") == "Take 2")
    }
}
