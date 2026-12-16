import Foundation
import Testing
@testable import GuitarCompanionCore

@Suite struct MeterTests {
    /// Each row gives the notated length, secondary accents and expected grouping.
    static let patterns: [(Int, [Int], String)] = [
        (2, [], "2/4"), (3, [], "3/4"), (4, [], "4/4"), (5, [3], "5/4 · 3+2"),
        (6, [3], "6/8 · 3+3"), (7, [3, 5], "7/8 · 3+2+2"),
        (9, [2, 4, 6], "9/8 · 2+2+2+3"), (9, [2, 4, 7], "9/8 · 2+2+3+2"),
        (9, [3, 6], "9/8 · 3+3+3"), (12, [3, 6, 9], "12/8 · 3+3+3+3")
    ]

    private func analyse(units: Int, accents: [Int], period: Double, pickup: Int, flat: Bool = false) throws -> SongAnalysis {
        let dir = try makeTempDir()
        defer { try? FileManager.default.removeItem(at: dir) }
        let url = dir.appendingPathComponent("drums.wav")
        let count = max(24, units * 5)
        try writeTone(to: url, seconds: Double(count) * period, sampleRate: 22_050) { i, rate in
            let time = Double(i) / rate - 0.08
            guard time >= 0 else { return 0 }
            let n = Int(time / period)
            let phase = time - Double(n) * period
            guard phase < 0.05 else { return 0 }
            let pos = (n + units - pickup) % units
            let level = flat ? 0.5 : pos == 0 ? 0.95 : accents.contains(pos) ? 0.6 : 0.24
            return Float(level * exp(-95 * phase) * sin(2 * .pi * 450 * phase))
        }
        return try AudioAnalyzer.analyze(stems: [.drums: url], stemsFolder: "test")
    }

    @Test(arguments: patterns)
    func detectsMeterAndPickup(units: Int, accents: [Int], label: String) throws {
        let song = try analyse(units: units, accents: accents, period: 0.38, pickup: 1)
        #expect(song.meter.label == label)
        #expect(song.meterConfidence > 0.5)
        #expect(song.beatsPerBar == units)
        let grid = song.clickGrid(duration: 8)
        #expect(grid.downbeats == Set(stride(from: 1, to: grid.beats.count, by: units)))
        #expect(song.metronomeBeat(at: 0.47)?.isDownbeat == true)
    }

    @Test func noAccentsDoesNotInventAConfidentMeter() throws {
        let song = try analyse(units: 4, accents: [], period: 0.5, pickup: 0, flat: true)
        #expect(song.meter == .fourFour)
        #expect(song.meterConfidence < 0.3)
        #expect(song.clickGrid(duration: 4).downbeats == [0, 4])
    }

    @Test func shortAndSilentInputFallsBack() {
        let result = MeterEstimator.estimate(beats: [0.0, 0.5], drums: [], bass: nil,
                                             sampleRate: 44100, chords: [])
        #expect(result == nil)
    }

    @Test func bassCanMarkTheBarAgainstEvenDrums() throws {
        let sr = 8000.0
        let beats = Array(stride(from: 0.1, to: 14, by: 0.5))
        var drums = [Float](repeating: 0, count: Int(14 * sr))
        var bass = drums
        for (i, time) in beats.enumerated() {
            for j in 0..<240 {
                let frame = Int(time * sr) + j
                drums[frame] = sin(Float(j) * 0.5)
                if i % 3 == 2 { bass[frame] = sin(Float(j) * 0.07) }
            }
        }
        let result = try #require(MeterEstimator.estimate(beats: beats, drums: drums, bass: bass,
                                                          sampleRate: sr, chords: []))
        #expect(result.meter == .threeFour)
        #expect(result.offset == 2)
    }

    @Test func fastCompoundMeterRecoversTheEighthNotes() throws {
        let song = try analyse(units: 6, accents: [3], period: 0.18, pickup: 0)
        #expect(song.meter == .sixEight)
        #expect(song.chords.allSatisfy { $0.chord == nil })
        let grid = song.clickGrid(duration: 4.3)
        #expect(grid.beats.count == 24)
        #expect(grid.downbeats == [0, 6, 12, 18])
        #expect(grid.groups == [3, 9, 15, 21])
        for (i, time) in grid.beats.enumerated() {
            #expect(abs(time - (0.08 + Double(i) * 0.18)) < 0.025)
            #expect(song.metronomeBeat(at: time + 0.001)?.number == i % 6 + 1)
        }
    }

    private var grouped: SongAnalysis {
        var song = SongAnalysis(stemsFolder: "test", detectedBPM: 120, bpmConfidence: 1,
                                detectedFirstBeat: 0, detectedKey: nil, keyConfidence: 0, chords: [])
        song.detectedMeter = MeterEstimate(meter: .nine2223, offset: 1, division: 2, confidence: 0.9)
        return song
    }

    @Test func manualGroupingAndDownbeatPersistAndResetIndependently() throws {
        var song = grouped
        let original = song.clickTrackFileName
        #expect(song.clickGrid(duration: 2.25).groups == [3, 5, 7])
        song.meterOverride = .nine2232
        #expect(song.hasCorrections)
        #expect(song.clickTrackFileName != original)
        #expect(song.clickGrid(duration: 2.25).groups == [3, 5, 8])
        song.setBeatOne(at: 0.5)
        let saved = try JSONDecoder().decode(SongAnalysis.self, from: JSONEncoder().encode(song))
        #expect(saved == song)
        #expect(saved.clickGrid(duration: 2.25).downbeats == [2])
        #expect(saved.metronomeBeat(at: 0.5)?.isDownbeat == true)
        var fresh = grouped
        fresh.restoreCorrections(from: saved)
        #expect(fresh.meter == .nine2232 && fresh.clickOffset == 2)
        fresh.resetCorrections()
        #expect(!fresh.hasCorrections && fresh.meter == .nine2223)
        #expect(fresh.clickOffset == 1 && fresh.clickTrackFileName == original)
    }

    @Test func earlierAnalysisDoesNotOverwriteNewDetection() throws {
        var old = grouped
        old.version = 2
        old.detectedMeter = nil
        var fresh = grouped
        fresh.restoreCorrections(from: try JSONDecoder().decode(SongAnalysis.self, from: JSONEncoder().encode(old)))
        #expect(fresh.meter == .nine2223 && fresh.clickOffset == 1)
        #expect(SongAnalysis.currentVersion > old.version)
    }

    @Test func countInUsesNotatedUnitsAndGroupAccents() {
        let count = CountIn(bars: 2, analysis: grouped).starting(at: 0)
        #expect(count.frames(sampleRate: 44100) == 198450)
        #expect(count.beats == 18)
        #expect(count.groups == [2, 4, 6, 11, 13, 15])
        #expect(grouped.practiceBPM(rate: 0.75, at: 1) == 90)
    }

    @Test func repeatedChordChangesCanIdentifyTheDownbeat() throws {
        var chords: [ChordSegment] = []
        for i in 0..<8 {
            let chord = Chord(root: i % 2 == 0 ? 0 : 7, isMinor: false)
            let start = 2 * Double(i)
            chords.append(ChordSegment(start: start, end: start + 2, chord: chord, confidence: 0.9))
        }
        let beats = Array(stride(from: 0.0, to: 16, by: 0.5))
        let found = try #require(MeterEstimator.estimate(beats: beats, drums: Array(repeating: 0, count: 128000),
                                                         bass: nil, sampleRate: 8000, chords: chords))
        #expect(found.meter == .fourFour && found.offset == 0)
    }

    @Test func changingMeterKeepsTheUsersMarkedBeatOne() {
        var song = grouped
        song.setBeatOne(at: 3.25)
        song.meterOverride = .fourFour
        #expect(song.metronomeBeat(at: 3.25)?.isDownbeat == true)
        #expect(song.clickGrid(duration: 4).downbeats.contains(13))
    }

    @Test func loudSnareBackbeatsDoNotDisplaceTheKick() throws {
        let sr = 8000.0
        let beats = Array(stride(from: 0.1, to: 16, by: 0.5))
        var drums = [Float](repeating: 0, count: Int(16 * sr))
        for (i, time) in beats.enumerated() {
            let beat = (i + 3) % 4
            let frequency = beat.isMultiple(of: 2) ? 70.0 : 1600.0
            let level = beat == 0 ? 0.65 : beat == 2 ? 0.35 : 0.95
            for j in 0..<400 {
                drums[Int(time * sr) + j] = Float(level * sin(2 * .pi * frequency * Double(j) / sr))
            }
        }
        let result = try #require(MeterEstimator.estimate(beats: beats, drums: drums, bass: nil,
                                                          sampleRate: sr, chords: []))
        #expect(result.meter == .fourFour)
        #expect(result.offset == 1)
    }

    @Test func alternatingBackbeatWithWeakContrastIsNotConfidentDupleMeter() throws {
        let beats = Array(stride(from: 0.1, to: 16, by: 0.5))
        var signal = [Float](repeating: 0, count: 128000)
        for (i, time) in beats.enumerated() {
            for j in 0..<240 {
                let level: Float = i.isMultiple(of: 2) ? 0.8 : 0.68
                signal[Int(time * 8000) + j] = level * sin(Float(j) * 0.5)
            }
        }
        let result = MeterEstimator.estimate(beats: beats, drums: signal, bass: nil, sampleRate: 8000, chords: [])
        #expect((result?.meter ?? .fourFour) == .fourFour)
        #expect((result?.confidence ?? 0) < 0.5)
    }

    @Test func aSecondaryThirdBeatStillIdentifiesFourFour() throws {
        let song = try analyse(units: 4, accents: [2], period: 0.5, pickup: 1)
        #expect(song.meter == .fourFour)
        #expect(song.clickOffset == 1)
    }

    @Test(arguments: [(7, [2, 4], Meter.seven223), (9, [2, 4, 6], Meter.nine2223),
                      (9, [2, 4, 7], Meter.nine2232), (12, [3, 6, 9], Meter.twelveEight)])
    func recoversFastGroupedPulses(units: Int, accents: [Int], expected: Meter) throws {
        let song = try analyse(units: units, accents: accents, period: 0.21, pickup: 0)
        #expect(song.meter == expected)
        let clicks = song.clickGrid(duration: Double(units * 5) * 0.21)
        #expect(clicks.beats.count == units * 5)
        #expect(clicks.downbeats == Set(stride(from: 0, to: units * 5, by: units)))
    }

    @Test func aReanalysisWithFinerSubdivisionsKeepsTheMarkedDownbeat() {
        var old = grouped
        old.detectedMeter = nil
        old.setBeatOne(at: 1.5)
        var fresh = grouped
        fresh.restoreCorrections(from: old)
        #expect(fresh.metronomeBeat(at: 1.5)?.isDownbeat == true)
    }

    @Test func malformedSubdivisionCannotStopTheClickClock() {
        var song = grouped
        song.detectedMeter = MeterEstimate(meter: .sixEight, offset: -1, division: 0, confidence: 0)
        #expect(song.clickDivision == 1)
        #expect((0..<6).contains(song.clickOffset))
    }

    @Test func quarterNoteBPMMatchesTheQuarterNoteClicks() throws {
        let song = try analyse(units: 2, accents: [], period: 0.38, pickup: 1)
        #expect(abs(song.practiceBPM(rate: 1, at: 1) - 60 / 0.38) < 1)
    }
}
