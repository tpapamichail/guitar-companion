import Accelerate
import Foundation

/// Pitch-class energy over time from a long-window spectrum.
struct Chromagram {
    /// One 12-element vector per frame (not normalised).
    var frames: [[Float]]
    var times: [Double]
    var hopSeconds: Double

    init(_ signal: [Float], sampleRate: Double) {
        // ~0.19 s window for semitone resolution down to the low E string.
        let frameSize = 1 << Int((log2(sampleRate * 0.186)).rounded())
        let spectral = SpectralFrames(frameSize: frameSize, hop: frameSize / 2, sampleRate: sampleRate)
        var map = [Int](repeating: -1, count: spectral.binCount)
        for b in 1..<spectral.binCount {
            let f = spectral.frequency(ofBin: b)
            guard f >= 60, f <= 2_100 else { continue }
            let midi = 69 + 12 * log2(f / 440)
            map[b] = ((Int(midi.rounded()) % 12) + 12) % 12
        }
        var frames: [[Float]] = [], times: [Double] = []
        spectral.forEachFrame(of: signal) { index, magnitudes in
            var chroma = [Float](repeating: 0, count: 12)
            for b in 0..<map.count where map[b] >= 0 { chroma[map[b]] += magnitudes[b] }
            frames.append(chroma)
            times.append(spectral.time(ofFrame: index))
        }
        self.frames = frames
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
