import Foundation
import Testing
@testable import GuitarCompanionCore

// MARK: - Synthetic material

private let sr = 44_100.0

private func clickTrack(bpm: Double, firstBeat: Double, seconds: Double, accentEvery: Int = 4) -> [Float] {
    var x = [Float](repeating: 0, count: Int(seconds * sr))
    var t = firstBeat, n = 0
    while t < seconds {
        let start = Int(t * sr)
        let freq: Float = n % accentEvery == 0 ? 1_500 : 1_000
        for i in 0..<Int(0.03 * sr) where start + i < x.count {
            let tt = Float(i) / Float(sr)
            x[start + i] += 0.8 * sin(2 * .pi * freq * tt) * exp(-tt * 120)
        }
        t += 60 / bpm; n += 1
    }
    return x
}

private func frequency(_ midi: Int) -> Float { 440 * pow(2, Float(midi - 69) / 12) }

/// Sustained notes with a few harmonics, like a keyboard or guitar pad.
private func notes(_ midi: [Int], seconds: Double) -> [Float] {
    let count = Int(seconds * sr)
    var x = [Float](repeating: 0, count: count)
    for m in midi {
        let f = frequency(m)
        for h in 1...4 {
            let amp = 0.15 / Float(h)
            let w = 2 * Float.pi * f * Float(h) / Float(sr)
            for i in 0..<count { x[i] += amp * sin(w * Float(i)) }
        }
    }
    let fade = Int(0.01 * sr)
    for i in 0..<fade { x[i] *= Float(i) / Float(fade); x[count - 1 - i] *= Float(i) / Float(fade) }
    return x
}

private func progression(_ chords: [[Int]], each seconds: Double, repeats: Int = 1) -> [Float] {
    (0..<repeats).flatMap { _ in chords.flatMap { notes($0, seconds: seconds) } }
}

private let cMajor = [48, 60, 64, 67], fMajor = [41, 60, 65, 69], gMajor = [43, 59, 62, 67]
private let aMinor = [45, 60, 64, 69], dMinor = [50, 62, 65, 69], eMajor = [40, 59, 64, 68]

// MARK: - Tests

@Suite struct MusicTheoryTests {
    @Test func namesUseCommonSpellings() {
        #expect(MusicalKey(tonic: 0, isMinor: false).name == "C major")
        #expect(MusicalKey(tonic: 9, isMinor: true).shortName == "Am")
        #expect(MusicalKey(tonic: 10, isMinor: false).shortName == "Bb")
        #expect(Chord(root: 6, isMinor: true).name == "F#m")
        #expect(Chord(root: 3, isMinor: false).name == "Eb")
    }

    @Test func transposingChordsAndKeysWrapsAroundTheOctave() {
        #expect(Chord(root: 11, isMinor: false).transposed(by: 2) == Chord(root: 1, isMinor: false))
        #expect(MusicalKey(tonic: 2, isMinor: true).transposed(by: -3) == MusicalKey(tonic: 11, isMinor: true))
    }
}

@Suite struct TempoEstimatorTests {
    @Test(arguments: [(120.0, 0.25), (90.0, 0.1), (140.0, 0.4), (75.0, 0.0)])
    func findsTempoAndBeatPhaseOfAClickTrack(bpm: Double, firstBeat: Double) {
        let estimate = TempoEstimator.estimate(clickTrack(bpm: bpm, firstBeat: firstBeat, seconds: 20), sampleRate: sr)
        #expect(abs(estimate.bpm - bpm) < 0.6, "got \(estimate.bpm)")
        let period = 60 / bpm
        let phaseError = abs(remainder(estimate.firstBeat - firstBeat, period))
        #expect(phaseError < 0.025, "first beat \(estimate.firstBeat)")
        #expect(estimate.confidence > 0.5)
    }

    @Test func silenceHasNoConfidentTempo() {
        let estimate = TempoEstimator.estimate([Float](repeating: 0, count: Int(10 * sr)), sampleRate: sr)
        #expect(estimate.confidence < 0.2)
    }
}

@Suite struct KeyEstimatorTests {
    @Test func majorProgressionGivesItsTonic() {
        let audio = progression([cMajor, fMajor, gMajor, cMajor], each: 1.5, repeats: 2)
        let estimate = KeyEstimator.estimate(audio, sampleRate: sr)
        #expect(estimate.key == MusicalKey(tonic: 0, isMinor: false), "got \(estimate.key.name)")
        #expect(estimate.confidence > 0.3)
    }

    @Test func harmonicMinorProgressionIsMinor() {
        let audio = progression([aMinor, dMinor, eMajor, aMinor], each: 1.5, repeats: 2)
        let estimate = KeyEstimator.estimate(audio, sampleRate: sr)
        #expect(estimate.key == MusicalKey(tonic: 9, isMinor: true), "got \(estimate.key.name)")
    }
}

@Suite struct ChordEstimatorTests {
    @Test func recognisesAProgressionWithBoundaries() {
        let audio = progression([cMajor, gMajor, aMinor, fMajor], each: 2)
        let segments = ChordEstimator.estimate(audio, sampleRate: sr, beatTimes: nil)
        let named = segments.filter { $0.chord != nil }
        #expect(named.map { $0.chord!.name } == ["C", "G", "Am", "F"], "got \(named.map { $0.chord!.name })")
        for (segment, start) in zip(named, [0.0, 2, 4, 6]) {
            #expect(abs(segment.start - start) < 0.5)
        }
        #expect(named.allSatisfy { $0.confidence > 0.2 })
    }

    @Test func silenceIsNoChord() {
        let audio = [Float](repeating: 0, count: Int(3 * sr)) + notes(cMajor, seconds: 3)
        let segments = ChordEstimator.estimate(audio, sampleRate: sr, beatTimes: nil)
        #expect(segments.first?.chord == nil)
        #expect(segments.last?.chord?.name == "C")
    }

    @Test func segmentsFollowTheBeatGridWhenGiven() {
        let audio = progression([cMajor, gMajor], each: 2)
        let beats = stride(from: 0.0, to: 4.0, by: 0.5).map { $0 }
        let segments = ChordEstimator.estimate(audio, sampleRate: sr, beatTimes: beats)
        #expect(segments.map { $0.chord?.name } == ["C", "G"])
        #expect(abs(segments[1].start - 2.0) < 0.01)
    }
}

@Suite struct AnalysisSourceTests {
    @Test func rhythmUsesDrumsAndHarmonyAvoidsDrumsAndVocals() {
        let six: [StemKind] = [.vocals, .drums, .bass, .guitar, .piano, .other]
        #expect(AudioAnalyzer.rhythmStems(six) == [.drums])
        #expect(AudioAnalyzer.harmonyStems(six) == [.bass, .guitar, .piano, .other])
        let two: [StemKind] = [.vocals, .instrumental]
        #expect(AudioAnalyzer.rhythmStems(two) == [.instrumental])
        #expect(AudioAnalyzer.harmonyStems(two) == [.instrumental])
    }
}
