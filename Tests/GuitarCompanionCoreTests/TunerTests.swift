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

@Suite struct TunerStreamTests {
    private func sine(_ f: Double, count: Int, from start: Int = 0, amplitude: Float = 0.4) -> [Float] {
        (start..<(start + count)).map { amplitude * Float(sin(2 * .pi * f * Double($0) / 48_000)) }
    }

    @Test func emitsAReadingEveryHopOnceTheWindowIsFull() {
        var stream = TunerStream(sampleRate: 48_000, window: 4_096, hop: 2_048)
        #expect(stream.feed(sine(110, count: 3_000)).isEmpty)
        let updates = stream.feed(sine(110, count: 5_200, from: 3_000))
        #expect(updates.count == 3)   // at 4096, 6144 and 8192 samples
        let last = try! #require(updates.last)
        #expect(abs((last.pitch?.frequency ?? 0) - 110) < 0.3)
        #expect(abs(last.peak - 0.4) < 0.01)
    }

    @Test func reportsClippingAndSilence() {
        var stream = TunerStream(sampleRate: 48_000, window: 2_048, hop: 2_048)
        let loud = stream.feed(sine(220, count: 2_048, amplitude: 1.2)).last!
        #expect(loud.isClipping)
        let quiet = stream.feed([Float](repeating: 0, count: 2_048)).last!
        #expect(quiet.pitch == nil)
        #expect(!quiet.isClipping)
    }
}
