import Foundation
import Testing
@testable import GuitarCompanionCore

private let sr = 48_000.0

/// Plucked-string-like tone: weak fundamental, strong harmonics, decaying.
private func string(_ f: Double, seconds: Double = 0.2, fundamental: Double = 0.3) -> [Float] {
    (0..<Int(seconds * sr)).map { i in
        let t = Double(i) / sr
        let partials = [fundamental, 1.0, 0.6, 0.4, 0.25].enumerated().map { h, a in a * sin(2 * .pi * f * Double(h + 1) * t) }
        return Float(0.3 * partials.reduce(0, +) * exp(-t * 2))
    }
}

@Suite struct PitchDetectorTests {
    @Test(arguments: [82.41, 110.0, 146.83, 196.0, 246.94, 329.63, 659.26])
    func detectsGuitarStringPitches(frequency: Double) throws {
        let pitch = try #require(PitchDetector.detect(string(frequency), sampleRate: sr))
        #expect(abs(pitch.frequency - frequency) / frequency < 0.002, "got \(pitch.frequency)")
        #expect(pitch.clarity > 0.8)
    }

    @Test func silenceAndNoiseHaveNoPitch() {
        #expect(PitchDetector.detect([Float](repeating: 0, count: 9_600), sampleRate: sr) == nil)
        var seed: UInt64 = 42
        let noise = (0..<9_600).map { _ -> Float in
            seed = seed &* 6364136223846793005 &+ 1442695040888963407
            return Float(Int64(bitPattern: seed >> 11) % 1000) / 4000
        }
        #expect(PitchDetector.detect(noise, sampleRate: sr) == nil)
    }
}

@Suite struct TunerNoteTests {
    @Test func nearestNoteAndCents() {
        let e = TunerReading(frequency: 82.41, reference: 440)
        #expect(e.noteName == "E" && e.octave == 2 && abs(e.cents) < 1)
        let sharpA = TunerReading(frequency: 110 * pow(2, 10.0 / 1200), reference: 440)
        #expect(sharpA.noteName == "A" && sharpA.octave == 2 && abs(sharpA.cents - 10) < 0.1)
        let flatG = TunerReading(frequency: 196 * pow(2, -20.0 / 1200), reference: 440)
        #expect(flatG.noteName == "G" && abs(flatG.cents + 20) < 0.1)
    }

    @Test func referencePitchShiftsTheScale() {
        let reading = TunerReading(frequency: 432, reference: 432)
        #expect(reading.noteName == "A" && reading.octave == 4 && abs(reading.cents) < 0.01)
    }

    @Test func standardTuningStringFinder() {
        #expect(TunerReading(frequency: 83, reference: 440).nearestStandardString == 6)
        #expect(TunerReading(frequency: 330, reference: 440).nearestStandardString == 1)
    }
}
