import AVFoundation
import Foundation
import Testing
@testable import GuitarCompanionCore

@Suite struct VocalLevelerTests {
    /// Phrases (2 s each) with silence between: loud, quiet, loud, very quiet.
    let phrases: [(start: Double, amplitude: Float)] = [(0, 0.9), (3, 0.09), (6, 0.6), (9, 0.07)]

    func writePhrases(_ url: URL) throws {
        try writeTone(to: url, seconds: 12) { i, sr in
            let t = Double(i) / sr
            guard let p = self.phrases.first(where: { t >= $0.start && t < $0.start + 2 }) else { return 0 }
            return p.amplitude * sin(Float(2 * .pi * 220 * t))
        }
    }

    @Test func evensOutLoudAndQuietPhrases() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let input = dir.appendingPathComponent("vocals.wav"), output = dir.appendingPathComponent("leveled.wav")
        try writePhrases(input)
        let original = try Data(contentsOf: input)
        try VocalLeveler.render(input, to: output)

        let before = try phrases.map { try audioLevelDB(input, $0.start + 0.5, $0.start + 1.5) }
        let after = try phrases.map { try audioLevelDB(output, $0.start + 0.5, $0.start + 1.5) }
        #expect(before.max()! - before.min()! > 20)
        #expect(after.max()! - after.min()! < 4, "phrase levels after (dB): \(after)")
        #expect(try audioPeak(output) <= 1)
        #expect(try Data(contentsOf: input) == original)  // the stem itself is never changed
    }

    @Test func leavesSilenceAndBackgroundNoiseAlone() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let input = dir.appendingPathComponent("vocals.wav"), output = dir.appendingPathComponent("leveled.wav")
        // A phrase, then 3 s of faint hiss at -66 dB that must not be boosted.
        try writeTone(to: input, seconds: 6) { i, sr in
            let t = Double(i) / sr
            return t < 2 ? 0.3 * sin(Float(2 * .pi * 220 * t)) : 0.0005 * Float.random(in: -1...1)
        }
        try VocalLeveler.render(input, to: output)
        let hissBefore = try audioLevelDB(input, 3, 5.5), hissAfter = try audioLevelDB(output, 3, 5.5)
        #expect(hissAfter < hissBefore + 1, "hiss \(hissBefore) → \(hissAfter) dB")
    }

    @Test func keepsLengthRateAndChannels() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let input = dir.appendingPathComponent("vocals.wav"), output = dir.appendingPathComponent("leveled.wav")
        try writeTone(to: input, seconds: 1.3, sampleRate: 48_000)
        try VocalLeveler.render(input, to: output)
        let a = try AVAudioFile(forReading: input), b = try AVAudioFile(forReading: output)
        #expect(b.length == a.length)
        #expect(b.processingFormat.sampleRate == 48_000)
        #expect(b.processingFormat.channelCount == a.processingFormat.channelCount)
    }
}
