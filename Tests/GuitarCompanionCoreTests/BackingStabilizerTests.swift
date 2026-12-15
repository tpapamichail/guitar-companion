import AVFoundation
import Foundation
import Testing
@testable import GuitarCompanionCore

@Suite struct BackingStabilizerTests {
    @Test func liftsOnlyVoiceRelatedDipsAndLinksAllBackingLanes() throws {
        let dir = try makeTempDir()
        defer { try? FileManager.default.removeItem(at: dir) }
        let voice = dir.appendingPathComponent("vocals.wav")
        let bass = dir.appendingPathComponent("bass.wav")
        let drums = dir.appendingPathComponent("drums.wav")
        let duration = 16.013
        try writeTone(to: voice, seconds: duration, sampleRate: 12_000) { i, sr in
            let t = Double(i) / sr
            return (3..<6).contains(t) || (9..<15).contains(t) ? 0.32 * sin(Float(t * 660 * .pi)) : 0
        }
        for (file, scale) in [(bass, Float(1)), (drums, Float(0.5))] {
            try writeTone(to: file, seconds: duration, sampleRate: 12_000) { i, sr in
                let t = Double(i) / sr
                if i == 61_200 { return 0.96 * scale }
                let amplitude: Float = (3..<8).contains(t) ? 0.16 : (t < 12 ? 0.26 : 0.0001)
                return amplitude * scale * sin(Float(t * 220 * .pi))
            }
        }
        let original = try Data(contentsOf: bass)
        let sources: [StemKind: URL] = [.vocals: voice, .bass: bass, .drums: drums]
        let processed = try BackingStabilizer.processedStems(sources)
        let b = try #require(processed[.bass]), d = try #require(processed[.drums])
        #expect(processed[.vocals] == voice)
        #expect(b != bass && d != drums)
        #expect(try Data(contentsOf: bass) == original)
        func boost(_ input: URL, _ output: URL, _ start: Double) throws -> Double {
            try audioLevelDB(output, start, start + 0.6) - audioLevelDB(input, start, start + 0.6)
        }
        let gain = try boost(bass, b, 3.8)
        #expect(gain > 2.5 && gain <= 4.01)
        #expect(abs(try boost(drums, d, 3.8) - gain) < 0.01)
        #expect(try audioPeak(b) <= 1)
        for t in [1.0, 6.9, 10.1, 13.0] {
            #expect(abs(try boost(bass, b, t)) < 0.05)
        }
        let file = try AVAudioFile(forReading: b)
        #expect(file.length == (try AVAudioFile(forReading: bass)).length)
        #expect(file.processingFormat.sampleRate == 12_000)
        #expect(file.processingFormat.channelCount == 2)
        var mixer = MixerState(stems: Array(sources.keys))
        mixer.stabilizeBacking = true
        let exported = dir.appendingPathComponent("export.wav")
        try MixdownExporter.export(stems: sources, mixer: ExportSelection.withoutVocals.mixer(from: mixer),
                                   to: exported, format: .wav)
        let drop = try audioLevelDB(exported, 1, 1.6) - audioLevelDB(exported, 3.8, 4.4)
        #expect(abs(drop) < 1.8)
        let created = try b.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate
        #expect(try BackingStabilizer.processedStems(sources) == processed)
        #expect(try b.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate == created)
    }

    @Test func independentVocalAndBackingChangesDoNotTriggerCompensation() {
        // A singer entering on top of a constant backing, followed by a
        // change in instrumentation while the singer holds a steady note.
        let music = (0..<200).map { $0 < 100 ? 0.04 : 0.016 }
        let voice = (0..<200).map { (60..<150).contains($0) ? 0.024 : 0 }
        let gains = BackingStabilizer.gains(voice: voice, music: music, peaks: Array(repeating: 0.4, count: 200))
        #expect(gains.allSatisfy { $0 == 1 })
    }

    @Test func gainRampsAreBoundedOnBothSidesOfAPeak() throws {
        let music = (0..<180).map { (50..<135).contains($0) ? 0.012 : 0.04 }
        let voice = music.map { 0.04 - $0 }
        var peaks = [Float](repeating: 0.4, count: music.count)
        peaks[90] = 0.99
        let gains = BackingStabilizer.gains(voice: voice, music: music, peaks: peaks)
        try #require(gains.count == music.count)
        #expect(gains[70] > 1.5 && gains[110] > 1.5)
        #expect(gains[90] <= 1.001 && gains[91] <= 1.001)
        for (start, end) in zip(gains, gains.dropFirst()) {
            #expect(abs(20 * log10(end / start)) <= 0.501)
        }
    }

    @Test func silentVoiceNeedsNoCopiesAndUnalignedInputsAreRejected() throws {
        let dir = try makeTempDir()
        defer { try? FileManager.default.removeItem(at: dir) }
        let vocals = dir.appendingPathComponent("vocals.wav"), music = dir.appendingPathComponent("instrumental.wav")
        try writeTone(to: vocals) { _, _ in 0 }
        try writeTone(to: music)
        let sources: [StemKind: URL] = [.vocals: vocals, .instrumental: music]
        #expect(try BackingStabilizer.processedStems(sources) == sources)
        try writeTone(to: music, seconds: 0.6)
        #expect(throws: PlayerError.self) { try BackingStabilizer.processedStems(sources) }
    }
}
