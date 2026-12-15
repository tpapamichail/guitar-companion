import Foundation
import Testing
@testable import GuitarCompanionCore

@Suite struct AdaptiveBeatTests {
    /// Record the expected beat positions independently of the analyser.
    private func analyse(_ beats: [Double], missing: Set<Int> = [], subdivisions: Bool = false) throws -> SongAnalysis {
        let dir = try makeTempDir()
        defer { try? FileManager.default.removeItem(at: dir) }
        let drums = dir.appendingPathComponent("drums.wav")
        let rate = 44_100.0
        var samples = [Float](repeating: 0, count: Int((beats.last! + 0.2) * rate))
        func hit(_ time: Double, level: Float) {
            let start = Int((time * rate).rounded())
            for i in 0..<1200 {
                let t = Float(i) / Float(rate)
                samples[start + i] += level * sin(2 * .pi * 1000 * t) * exp(-120 * t)
            }
        }
        for (i, time) in beats.enumerated() {
            if !missing.contains(i) { hit(time, level: i.isMultiple(of: 4) ? 0.9 : 0.6) }
            if subdivisions && i > 0 { hit((beats[i - 1] + time) / 2, level: 0.08) }
        }
        try writeTone(to: drums, seconds: Double(samples.count) / rate) { i, _ in samples[i] }
        return try AudioAnalyzer.analyze(stems: [.drums: drums], stemsFolder: "stems/test")
    }

    @Test func followsTempoChangesThroughMissingHits() throws {
        var beats = [0.2]
        for i in 0..<48 {
            let period = i < 16 ? 0.5 : (i < 32 ? 0.42 : 0.56)
            beats.append(beats.last! + period)
        }
        let result = try analyse(beats, missing: [7, 23, 24], subdivisions: true)
        let grid = result.clickGrid(duration: beats.last! + 0.2)
        try #require(grid.beats.count == beats.count)
        let errors = zip(grid.beats, beats).map { abs($0 - $1) }
        let maxError = try #require(errors.max())
        #expect(maxError < 0.025)
        #expect(grid.downbeats == Set(stride(from: 0, to: beats.count, by: 4)))
        for (index, time) in beats.enumerated() {
            let light = try #require(result.metronomeBeat(at: time + 0.025))
            #expect(light.number == index % 4 + 1 && light.pulse > 0.65)
        }
    }

    @Test func followsGradualAccelerandoAndRitardando() throws {
        var beats = [0.15]
        for i in 0..<60 {
            beats.append(beats.last! + 0.43 + Double(abs(30 - i)) * 0.005)
        }
        let result = try analyse(beats)
        let found = result.beatTimes(duration: beats.last! + 0.2)
        try #require(found.count == beats.count)
        let errors = zip(found, beats).map { abs($0 - $1) }
        let maxError = try #require(errors.max())
        #expect(maxError < 0.025)
    }

    private var variable: SongAnalysis {
        var song = SongAnalysis(stemsFolder: "test", detectedBPM: 120, bpmConfidence: 1,
                                detectedFirstBeat: 0.1, detectedKey: nil, keyConfidence: 0, chords: [])
        song.detectedBeats = [0.1, 0.6, 1.1, 1.5, 1.9, 2.3, 2.7, 3.1, 3.5, 3.9]
        return song
    }

    @Test func manualDownbeatMovesTheWholeMapAndTempoOverrideCanBeReset() throws {
        var song = variable
        let file = song.clickTrackFileName
        song.setBeatOne(at: 1.55)
        let grid = song.clickGrid(duration: 2.4)
        try #require(grid.beats.count == 6)
        #expect(grid.downbeats == [3])
        #expect(abs(grid.beats[1] - 0.65) < 1e-8)
        #expect(abs(grid.beats[4] - 1.95) < 1e-8)
        #expect(song.metronomeBeat(at: 1.55)?.number == 1)
        #expect(song.clickTrackFileName != file)
        song.bpmOverride = 60
        #expect(song.beatTimes(duration: 2.4).count == 3)
        song.resetCorrections()
        #expect(song.clickTrackFileName == file)
        #expect(song.beatTimes(duration: 1.5) == [0.1, 0.6, 1.1])
        song.setBeatOne(at: 1.35)
        #expect(song.beatTimes(duration: 2).allSatisfy { $0 >= 0 })
        #expect(song.metronomeBeat(at: 1.35)?.number == 1)
        #expect(song.clickGrid(duration: 2).downbeats == [2])
    }

    @Test func mapSurvivesPersistenceAndChangesTheCacheKey() throws {
        var song = variable
        let file = song.clickTrackFileName
        song.detectedBeats?[3] = 1.54
        #expect(song.clickTrackFileName != file)
        let data = try JSONEncoder().encode(song)
        #expect(try JSONDecoder().decode(SongAnalysis.self, from: data) == song)
        song.detectedBeats = nil
        song.version = 1
        let oldData = try JSONEncoder().encode(song)
        let old = try JSONDecoder().decode(SongAnalysis.self, from: oldData)
        #expect(old.version < SongAnalysis.currentVersion)
        #expect(old.beatTimes(duration: 1.8) == [0.1, 0.6, 1.1, 1.6])
    }

    @Test func silenceAndSparseHitsKeepTheConstantFallback() throws {
        let song = try analyse([0.1, 4.1, 8.1])
        #expect(song.detectedBeats == nil)
        #expect(song.beatTimes(duration: 8).count > 5)
    }

    @Test func unpulsedNoiseDoesNotCreateAnAdaptiveMap() {
        var seed: UInt64 = 1234
        let noise: [Float] = (0..<(12 * 44100)).map { _ in
            seed = seed &* 6364136223846793005 &+ 1
            return Float(seed >> 40) / 8388608 - 1
        }
        let result = TempoEstimator.estimate(noise, sampleRate: 44100)
        #expect(result.beats == nil)
        #expect(result.confidence < 0.5)
    }

    @Test func missingHitsReduceConfidence() throws {
        let beats = Array(stride(from: 0.2, to: 12, by: 0.5))
        let song = try analyse(beats, missing: [3, 4, 10, 14, 17])
        #expect(song.detectedBeats != nil)
        #expect(song.bpmConfidence < 0.9)
    }

    @Test func aWeakEarlyFillAtTheEndDoesNotAddAnExtraBeat() throws {
        var envelope = [Float](repeating: 0, count: 1600)
        for index in stride(from: 100, to: 1600, by: 100) { envelope[index] = 1 }
        envelope[1583] = 0.35
        let result = try #require(BeatTracker.track(envelope, fps: 200, offset: 0, duration: 8))
        #expect(result.beats == Array(stride(from: 0.0, to: 8.0, by: 0.5)))
    }

    @Test func switchingToFixedTempoAndBackPreservesOtherCorrections() {
        var song = variable
        song.setBeatOne(at: 1.55)
        let before = song.clickGrid(duration: 4)
        song.setFixedTempo(song.detectedBPM)
        #expect(!song.followsTempoChanges)
        #expect(abs(song.practiceBPM(rate: 1, at: 1.55) - 120) < 0.01)
        song.bpmOverride = nil
        #expect(song.followsTempoChanges)
        #expect(song.clickGrid(duration: 4).beats == before.beats)
        #expect(song.clickGrid(duration: 4).downbeats == before.downbeats)
        #expect(abs(song.practiceBPM(rate: 1, at: 1.55) - 150) < 0.01)
    }
}
