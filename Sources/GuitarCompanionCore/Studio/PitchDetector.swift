import Accelerate
import Foundation

public struct DetectedPitch: Hashable, Sendable {
    public var frequency: Double
    /// 0…1 periodicity (1 = perfectly periodic).
    public var clarity: Double
}

/// YIN fundamental-frequency estimation (de Cheveigné & Kawahara, 2002),
/// tuned for guitar: 60 Hz – 1.4 kHz. Robust to a weak fundamental, which is
/// typical of the low strings.
public enum PitchDetector {
    static let minFrequency = 60.0, maxFrequency = 1_400.0
    static let threshold: Float = 0.12
    static let acceptance: Float = 0.25

    public static func detect(_ x: [Float], sampleRate: Double) -> DetectedPitch? {
        let tauMin = Int(sampleRate / maxFrequency), tauMax = Int(sampleRate / minFrequency)
        let window = x.count - tauMax - 2
        guard window >= tauMax else { return nil }
        var energy: Float = 0
        vDSP_svesq(x, 1, &energy, vDSP_Length(x.count))
        guard (energy / Float(x.count)).squareRoot() > 1e-4 else { return nil }

        // Difference function and its cumulative-mean normalisation.
        var d = [Float](repeating: 0, count: tauMax + 2)
        var diff = [Float](repeating: 0, count: window)
        x.withUnsafeBufferPointer { p in
            for tau in 1...(tauMax + 1) {
                vDSP_vsub(p.baseAddress! + tau, 1, p.baseAddress!, 1, &diff, 1, vDSP_Length(window))
                vDSP_svesq(diff, 1, &d[tau], vDSP_Length(window))
            }
        }
        var normalised = [Float](repeating: 1, count: tauMax + 2)
        var running: Float = 0
        for tau in 1...(tauMax + 1) {
            running += d[tau]
            normalised[tau] = running > 0 ? d[tau] * Float(tau) / running : 1
        }

        // First dip under the threshold (then its local minimum), else the global minimum.
        var best = -1
        var tau = tauMin
        while tau <= tauMax {
            if normalised[tau] < threshold {
                while tau + 1 <= tauMax && normalised[tau + 1] < normalised[tau] { tau += 1 }
                best = tau
                break
            }
            tau += 1
        }
        if best < 0 {
            best = (tauMin...tauMax).min { normalised[$0] < normalised[$1] }!
        }
        guard normalised[best] < acceptance else { return nil }

        // Parabolic interpolation for sub-sample period.
        let a = normalised[best - 1], b = normalised[best], c = normalised[best + 1]
        let denominator = a - 2 * b + c
        let shift = denominator != 0 ? 0.5 * (a - c) / denominator : 0
        let period = Double(best) + Double(max(-0.5, min(0.5, shift)))
        return DetectedPitch(frequency: sampleRate / period, clarity: Double(1 - b))
    }
}

/// A detected frequency expressed as the nearest note and the offset in cents.
public struct TunerReading: Hashable, Sendable {
    public var frequency: Double
    public var reference: Double
    public var midiNote: Int
    public var cents: Double

    public init(frequency: Double, reference: Double = 440) {
        self.frequency = frequency
        self.reference = reference
        let exact = 69 + 12 * log2(frequency / reference)
        midiNote = Int(exact.rounded())
        cents = (exact - Double(midiNote)) * 100
    }

    public var noteName: String { PitchNames.name(midiNote) }
    public var octave: Int { midiNote / 12 - 1 }

    /// Guitar string number (1 = high E … 6 = low E) closest in standard tuning.
    public var nearestStandardString: Int {
        let strings = [64, 59, 55, 50, 45, 40]
        let exact = 69 + 12 * log2(frequency / reference)
        return strings.indices.min { abs(Double(strings[$0]) - exact) < abs(Double(strings[$1]) - exact) }! + 1
    }
}
