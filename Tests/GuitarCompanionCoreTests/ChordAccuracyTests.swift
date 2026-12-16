import Foundation
import Testing
@testable import GuitarCompanionCore

@Suite struct ChordAccuracyTests {
    private let rate = 44_100.0

    /// A short strum with decaying harmonics. Use the actual fretted notes,
    /// including doubled roots and fifths, rather than equal-weight triads.
    private func strum(_ notes: [Int], tuning: Double = 440, seconds: Double = 0.5) -> [Float] {
        var samples = [Float](repeating: 0, count: Int(seconds * rate))
        for (string, midi) in notes.enumerated() {
            let start = Int(Double(string) * 0.009 * rate)
            let frequency = tuning * pow(2, Double(midi - 69) / 12)
            for i in start..<samples.count {
                let t = Double(i - start) / rate
                let phase = 2 * Double.pi * frequency * t
                let tone = sin(phase) + 0.6 * sin(2 * phase) + 0.4 * sin(3 * phase) + 0.2 * sin(5 * phase)
                samples[i] += Float(0.08 * exp(-3 * t) * tone)
            }
        }
        return samples
    }

    @Test(arguments: [432.0, 440.0, 449.0])
    func recognisesGuitarShapesAcrossTunings(tuning: Double) {
        let chords = Chord.all.filter { $0.quality == .major || $0.quality == .minor }
        checkShapes(chords, tuning: tuning, seconds: 0.5)
    }

    @Test func extendedShapesAcrossAllKeys() {
        let chords = Chord.all.filter { $0.quality != .major && $0.quality != .minor }
        checkShapes(chords, tuning: 440, seconds: 1)
    }

    private func checkShapes(_ chords: [Chord], tuning: Double, seconds: Double) {
        let openStrings = [40, 45, 50, 55, 59, 64]
        let audio = chords.flatMap { chord in
            let notes = zip(openStrings, chord.guitarShape.frets).compactMap { midi, fret in
                fret.map { midi + $0 }
            }
            return strum(notes, tuning: tuning, seconds: seconds)
        }
        let beats = chords.indices.map { Double($0) * seconds }
        let segments = ChordEstimator.estimate(audio, sampleRate: rate, beatTimes: beats)
        let missed = zip(chords, beats).compactMap { chord, time -> String? in
            let actual = segments.first { $0.start <= time && time < $0.end }?.chord
            return actual == chord ? nil : "\(chord.name) → \(actual?.name ?? "-")"
        }
        #expect(missed.isEmpty, "Missed \(missed.count) of \(chords.count) at \(tuning) Hz: \(missed)")
    }

    @Test(arguments: [0.375, 0.5, 0.75])
    func preservesOneBeatChangeBetweenRelatedChords(beat: Double) {
        let c = strum([48, 52, 55, 60, 64], seconds: beat)
        let am = strum([45, 52, 57, 60, 64], seconds: beat)
        let beats = (0..<5).map { Double($0) * beat }
        let segments = ChordEstimator.estimate(c + c + am + c + c, sampleRate: rate, beatTimes: beats)
        #expect(segments.map { $0.chord?.name } == ["C", "Am", "C"])
        #expect(segments.map(\.start) == [0, 2 * beat, 3 * beat])
    }

    @Test(arguments: [40, 45, 50, 55, 59, 64])
    func aSingleStringWithOvertonesIsNotATriad(midi: Int) {
        let segments = ChordEstimator.estimate(strum([midi], seconds: 1), sampleRate: rate, beatTimes: nil)
        #expect(!segments.isEmpty && segments.allSatisfy { $0.chord == nil })
    }

    @Test func broadbandNoiseIsNotATriad() {
        var seed: UInt64 = 123
        let noise = (0..<Int(rate * 2)).map { _ -> Float in
            seed = seed &* 6364136223846793005 &+ 1
            return Float(seed >> 40) / 8388608 - 1
        }
        let segments = ChordEstimator.estimate(noise, sampleRate: rate, beatTimes: [0, 0.5, 1, 1.5])
        #expect(!segments.isEmpty && segments.allSatisfy { $0.chord == nil })
    }

    @Test func partialBeatsWithoutFrameCentresDoNotInventRests() {
        let audio = strum([48, 52, 55, 60, 64], seconds: 1.15)
        for offset in [0.03, 0.08] {
            let beats = [offset, offset + 0.5, offset + 1]
            let segments = ChordEstimator.estimate(audio, sampleRate: rate, beatTimes: beats)
            #expect(segments.map { $0.chord?.name } == ["C"])
            #expect(segments.first?.start == 0)
            #expect(segments.last?.end == Double(audio.count) / rate)
        }
    }

    @Test func preservesAFullBeatOfSilence() {
        let c = strum([48, 52, 55, 60, 64])
        let rest = [Float](repeating: 0, count: c.count)
        let segments = ChordEstimator.estimate(c + rest + c, sampleRate: rate, beatTimes: [0, 0.5, 1])
        #expect(segments.map { $0.chord?.name } == ["C", nil, "C"])
    }

    @Test func recognisesInversionsWithABrightMelody() {
        // C/E, Am/E, F/A, G/B under a higher passing tone.
        let shapes = [[40, 48, 55, 60, 64], [40, 45, 52, 57, 60], [45, 53, 60, 65], [47, 55, 62, 67]]
        let melody = [74, 71, 79, 76]
        var audio: [Float] = []
        for (shape, note) in zip(shapes, melody) {
            var chord = strum(shape, seconds: 1)
            for (i, sample) in strum([note], seconds: 0.25).enumerated() {
                chord[i] += 1.5 * sample
            }
            audio += chord
        }
        let beats = Array(stride(from: 0.0, to: 4, by: 0.5))
        let segments = ChordEstimator.estimate(audio, sampleRate: rate, beatTimes: beats)
        #expect(segments.map { $0.chord?.name } == ["C/E", "Am/E", "F/A", "G/B"])
    }

    @Test(arguments: [true, false])
    func seventhsAndSuspensionsWithAndWithoutBeats(grid: Bool) {
        let shapes = [[48, 52, 55, 59], [45, 52, 55, 60, 64], [50, 57, 62, 64],
                      [50, 57, 62, 67], [50, 57, 62, 66], [43, 47, 50, 55, 59, 65], [48, 52, 55, 60, 64]]
        let audio = shapes.flatMap { strum($0, seconds: 1) }
        let beats = grid ? shapes.indices.map { Double($0) } : nil
        let segments = ChordEstimator.estimate(audio, sampleRate: rate, beatTimes: beats)
        #expect(segments.map { $0.chord?.name } == ["Cmaj7", "Am7", "Dsus2", "Dsus4", "D", "G7", "C"])
    }

    @Test func clearExtendedChordsCanBeConfident() {
        let chords = [[48, 52, 55, 59], [45, 48, 52, 55], [50, 57, 64], [50, 57, 67]]
        let audio = chords.flatMap { strum($0, seconds: 1) }
        let segments = ChordEstimator.estimate(audio, sampleRate: rate, beatTimes: [0, 1, 2, 3])
        #expect(segments.map { $0.chord?.name } == ["Cmaj7", "Am7", "Dsus2", "Dsus4"])
        #expect(segments.allSatisfy { !$0.isUncertain })
    }

    @Test(arguments: [true, false])
    func bassCanChangeUnderAHeldChord(grid: Bool) {
        let shapes = [[48, 55, 60, 64], [40, 55, 60, 64], [43, 55, 60, 64], [38, 55, 60, 64]]
        let audio = shapes.flatMap { strum($0, seconds: 1) }
        let beats = grid ? Array(stride(from: 0.0, to: 4, by: 0.5)) : nil
        let segments = ChordEstimator.estimate(audio, sampleRate: rate, beatTimes: beats)
        #expect(segments.map { $0.chord?.name } == ["C", "C/E", "C/G", "C/D"])
        for (i, segment) in segments.enumerated() {
            #expect(abs(segment.start - Double(i)) <= (grid ? 0 : 0.15))
        }
    }

    @Test func recognisesSeventhsWithLowBassInversions() {
        let chords = [[28, 48, 55, 59, 64], [35, 43, 50, 53, 59], [36, 45, 52, 55, 60]]
        let audio = chords.flatMap { strum($0, seconds: 1) }
        let segments = ChordEstimator.estimate(audio, sampleRate: rate, beatTimes: [0, 1, 2])
        #expect(segments.map { $0.chord?.name } == ["Cmaj7/E", "G7/B", "Am7/C"])
    }

    @Test func shortPassingBassDoesNotSplitTheChord() {
        var audio = strum([48, 52, 55, 60, 64], seconds: 1)
        for (i, sample) in strum([40], seconds: 0.12).enumerated() {
            audio[i + Int(rate * 0.4)] += sample
        }
        let segments = ChordEstimator.estimate(audio, sampleRate: rate, beatTimes: nil)
        #expect(segments.map { $0.chord?.name } == ["C"])
    }

    @Test func reanalysesSongsFromThePreviousChordDetector() {
        #expect(SongAnalysis.currentVersion > 4)
    }
}
