import AVFoundation
import Testing
@testable import GuitarCompanionCore

/// Offline comparison using the macOS General MIDI sound bank. The score is
/// the fraction of time labelled correctly, including mistakes at boundaries.
@Suite(.enabled(if: ProcessInfo.processInfo.environment["GC_CHORD_BENCHMARK"] == "1"))
struct ChordBenchmarkTests {
    private let rate = 44_100
    private let bank = URL(fileURLWithPath: "/System/Library/Components/CoreAudio.component/Contents/Resources/gs_instruments.dls")

    @Test func recognisesStrummedProgressionsAcrossInstruments() throws {
        // I V vi IV ii iii IV V in all twelve keys, one second per chord.
        let pattern = [(0, false), (7, false), (9, true), (5, false), (2, true), (4, true), (5, false), (7, false)]
        let chords = (0..<12).flatMap { key in
            pattern.map { Chord(root: key + $0.0, isMinor: $0.1) }
        }
        let beats = (0..<(chords.count * 2)).map { Double($0) / 2 }
        // Piano, nylon, steel, clean electric and overdriven guitar.
        let programs: [UInt8] = [0, 24, 25, 27, 29]
        var onBeat = 0.0, free = 0.0
        for program in programs {
            let samples = try render(chords, program: program)
            func correctSeconds(_ grid: [Double]?) -> Double {
                let segments = ChordEstimator.estimate(samples, sampleRate: Double(rate), beatTimes: grid)
                var correct = 0.0
                for (i, chord) in chords.enumerated() {
                    let start = Double(i)
                    for segment in segments where segment.chord == chord {
                        correct += max(0, min(segment.end, start + 1) - max(segment.start, start))
                    }
                }
                return correct
            }
            onBeat += correctSeconds(beats)
            free += correctSeconds(nil)
        }
        let total = Double(chords.count * programs.count)
        print("Correct seconds out of \(total) with grid \(onBeat), without grid \(free)")
        #expect(onBeat / total > 0.90)
        #expect(free / total > 0.90)
    }

    private func render(_ chords: [Chord], program: UInt8) throws -> [Float] {
        let engine = AVAudioEngine()
        let sampler = AVAudioUnitSampler()
        engine.attach(sampler)
        let format = AVAudioFormat(standardFormatWithSampleRate: Double(rate), channels: 2)!
        engine.connect(sampler, to: engine.mainMixerNode, format: format)
        try sampler.loadSoundBankInstrument(at: bank, program: program, bankMSB: 0x79, bankLSB: 0)
        try engine.enableManualRenderingMode(.offline, format: format, maximumFrameCount: 4096)
        try engine.start()
        defer { engine.stop() }
        let buffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: 4096)!
        var samples = [Float]()
        samples.reserveCapacity(rate * chords.count)
        func play(_ count: Int) throws {
            var left = count
            while left > 0 {
                let status = try engine.renderOffline(AVAudioFrameCount(min(left, 4096)), to: buffer)
                try #require(status == .success && buffer.frameLength > 0)
                samples += UnsafeBufferPointer(start: buffer.floatChannelData![0], count: Int(buffer.frameLength))
                left -= Int(buffer.frameLength)
            }
        }
        for chord in chords {
            let notes = zip([40, 45, 50, 55, 59, 64], chord.guitarShape.frets).compactMap { midi, fret in
                fret.map { UInt8(midi + $0) }
            }
            for note in notes {
                sampler.startNote(note, withVelocity: 88 + note % 17, onChannel: 0)
                try play(500)
            }
            try play(rate - notes.count * 500)
            for note in notes { sampler.stopNote(note, onChannel: 0) }
        }
        return samples
    }
}
