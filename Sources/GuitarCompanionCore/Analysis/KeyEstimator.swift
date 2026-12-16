import Accelerate
import Foundation

/// Pitch-class energy over time from a long-window spectrum.
struct Chromagram {
    /// One 12-element vector per frame (not normalised).
    var frames: [[Float]]
    var times: [Double]
    let bassNotes: [Int?]
    /// Pitch classes with evidence below middle C, before octave folding.
    let lowNotes: [Set<Int>]
    var hopSeconds: Double

    init(_ signal: [Float], sampleRate: Double) {
        // ~0.19 s window for semitone resolution down to the low E string.
        let frameSize = 1 << Int((log2(sampleRate * 0.186)).rounded())
        let spectral = SpectralFrames(frameSize: frameSize, hop: frameSize / 2, sampleRate: sampleRate)
        let binHz = spectral.frequency(ofBin: 1)
        let first = max(1, Int(35 / binHz))
        let upperBound = min(spectral.binCount - 1, Int(2_100 / binHz) + 1)
        let bins = first..<max(first, upperBound)
        var times: [Double] = []
        var peaks: [[(midi: Double, level: Float)]] = []
        var x = 0.0, y = 0.0, weight = 0.0
        spectral.forEachFrame(of: signal) { index, magnitudes in
            var frame: [(Double, Float)] = []
            let floor = (magnitudes[bins].max() ?? 0) * 0.03
            for b in bins {
                let left = magnitudes[b - 1], centre = magnitudes[b], right = magnitudes[b + 1]
                guard centre > floor, centre > left, centre >= right else { continue }
                // Interpolate a Hann peak before rounding to semitones. At low E
                // a single FFT bin spans roughly a whole semitone.
                let offset = 2 * (right - left) / (left + 2 * centre + right)
                let frequency = (Double(b) + Double(offset)) * binHz
                let midi = 69 + 12 * log2(frequency / 440)
                // Reduce fifths and major thirds contributed by a lower note's
                // third and fifth partials. Keep any excess from a played note.
                var level = centre
                for partial in [3, 5] where frequency / Double(partial) >= 55 {
                    let lower = Int((frequency / Double(partial) / binHz).rounded())
                    level -= magnitudes[lower] * 1.3 / Float(partial)
                }
                guard level > floor else { continue }
                frame.append((midi, level))
                // Fractional MIDI pitches wrap at half a semitone. Their
                // circular mean estimates a common tuning offset for the track.
                let angle = 2 * Double.pi * midi
                x += Double(level) * cos(angle)
                y += Double(level) * sin(angle)
                weight += Double(level)
            }
            peaks.append(frame)
            times.append(spectral.time(ofFrame: index))
        }
        // Fall back to A440 if pitch offsets are too dispersed to agree.
        let tuning = hypot(x, y) > 0.3 * weight ? atan2(y, x) / (2 * .pi) : 0
        // Preserve register before octave folding. Peaks arrive in ascending
        // frequency order. Ignore weak leakage below the lowest played note.
        var bass: [Int?] = [], low: [Set<Int>] = []
        self.frames = peaks.map { frame in
            var chroma = [Float](repeating: 0, count: 12)
            var notes: Set<Int> = []
            let threshold = (frame.map(\.level).max() ?? 0) * 0.12
            var lowest: Int?
            for (index, peak) in frame.enumerated() {
                let midi = peak.midi - tuning
                let pitch = Int(midi.rounded()) % 12
                if midi < 60.5 && peak.level >= threshold {
                    notes.insert(pitch)
                    if index == 0 { lowest = pitch }
                }
                // Roll off high partials that can masquerade as extensions.
                let weight = Float(exp2(min(0, (65 - midi) / 8)))
                chroma[pitch] += peak.level * weight
            }
            bass.append(lowest)
            low.append(notes)
            return chroma
        }
        bassNotes = bass
        lowNotes = low
        self.times = times
        hopSeconds = Double(spectral.hop) / sampleRate
    }
}

public struct KeyEstimate: Hashable, Sendable {
    public var key: MusicalKey
    /// 0…1: probability-like share of the best key against all 24.
    public var confidence: Double
}

/// Krumhansl–Kessler key profiles correlated with the song's average chroma.
public enum KeyEstimator {
    static let major: [Float] = [6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88]
    static let minor: [Float] = [6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17]

    public static func estimate(_ signal: [Float], sampleRate: Double) -> KeyEstimate {
        estimate(chroma: Chromagram(signal, sampleRate: sampleRate))
    }

    static func estimate(chroma: Chromagram) -> KeyEstimate {
        var profile = [Float](repeating: 0, count: 12)
        for frame in chroma.frames { for i in 0..<12 { profile[i] += frame[i] } }
        guard profile.contains(where: { $0 > 0 }) else { return KeyEstimate(key: MusicalKey(tonic: 0, isMinor: false), confidence: 0) }
        let scores = MusicalKey.all.map { key -> Float in
            let template = key.isMinor ? minor : major
            let rotated = (0..<12).map { template[(($0 - key.tonic) % 12 + 12) % 12] }
            return pearson(profile, rotated)
        }
        let best = scores.indices.max { scores[$0] < scores[$1] }!
        // Softmax with a temperature that makes a 0.1 correlation margin decisive.
        let weights = scores.map { exp(Double($0 - scores[best]) / 0.04) }
        return KeyEstimate(key: MusicalKey.all[best], confidence: 1 / weights.reduce(0, +))
    }

    static func pearson(_ a: [Float], _ b: [Float]) -> Float {
        let n = Float(a.count)
        let ma = a.reduce(0, +) / n, mb = b.reduce(0, +) / n
        var num: Float = 0, da: Float = 0, db: Float = 0
        for i in 0..<a.count {
            num += (a[i] - ma) * (b[i] - mb)
            da += (a[i] - ma) * (a[i] - ma)
            db += (b[i] - mb) * (b[i] - mb)
        }
        return da > 0 && db > 0 ? num / (da * db).squareRoot() : 0
    }
}
