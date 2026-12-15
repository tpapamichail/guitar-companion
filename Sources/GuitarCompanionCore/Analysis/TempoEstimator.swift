import Accelerate
import Foundation

public struct TempoEstimate: Hashable, Sendable {
    public var bpm: Double
    /// 0…1: how strongly the beat grid stands out from the rest of the signal.
    public var confidence: Double
    /// Time of the first beat at or after 0 s.
    public var firstBeat: Double
    /// Source seconds in playback order, or nil for the constant-tempo fallback.
    public var beats: [Double]?
}

/// Tempo and beat phase from a spectral-flux onset envelope.
///
/// BeatTracker follows local tempo changes. When the signal lacks a
/// reliable pulse, estimate a single period by autocorrelation followed
/// by a joint phase and period search over the whole song.
public enum TempoEstimator {
    static let minBPM = 50.0, maxBPM = 220.0

    public static func estimate(_ signal: [Float], sampleRate: Double) -> TempoEstimate {
        let (envelope, fps, offset) = onsetEnvelope(signal, sampleRate: sampleRate)
        let none = TempoEstimate(bpm: 120, confidence: 0, firstBeat: 0)
        guard envelope.count > Int(fps * 4), envelope.contains(where: { $0 > 0 }) else { return none }

        if let tracked = BeatTracker.track(envelope, fps: fps, offset: offset, duration: Double(signal.count) / sampleRate) {
            return tracked
        }

        // Coarse: autocorrelation with harmonic support and a tempo prior.
        let minLag = Int((60 / maxBPM * fps).rounded(.down)), maxLag = Int((60 / minBPM * fps).rounded(.up))
        let r = autocorrelation(envelope, maxLag: maxLag * 2)
        var bestLag = minLag, bestScore = -Float.infinity
        for lag in minLag...maxLag {
            let bpm = 60 * fps / Double(lag)
            let prior = Float(exp(-0.5 * pow(log2(bpm / 120) / 1.0, 2)))
            let score = (r[lag] + 0.5 * r[min(2 * lag, r.count - 1)]) * prior
            if score > bestScore { bestScore = score; bestLag = lag }
        }

        // Fine: period ±3 % and phase, maximising the comb sum.
        var best = (period: Double(bestLag), phase: 0.0, score: -Float.infinity)
        var step = Double(bestLag) * 0.97
        while step <= Double(bestLag) * 1.03 {
            let (phase, score, _) = bestPhase(envelope, period: step)
            if score > best.score { best = (step, phase, score) }
            step += 0.02
        }
        let (_, peak, mean) = bestPhase(envelope, period: best.period)
        let confidence = peak > 0 ? Double(max(0, min(1, 1 - mean / peak))) : 0

        let bpm = 60 * fps / best.period
        let period = 60 / bpm
        var first = best.phase / fps + offset
        first = first.truncatingRemainder(dividingBy: period)
        if first < 0 { first += period }
        return TempoEstimate(bpm: bpm, confidence: confidence, firstBeat: first)
    }

    /// Onset envelope, its frame rate, and the time of frame 0's centre.
    static func onsetEnvelope(_ signal: [Float], sampleRate: Double) -> ([Float], Double, Double) {
        let frameSize = sampleRate > 30_000 ? 1024 : 512
        let hop = max(1, Int((sampleRate / 200).rounded()))
        let frames = SpectralFrames(frameSize: frameSize, hop: hop, sampleRate: sampleRate)
        let bins = frames.binCount
        var previous = [Float](repeating: 0, count: bins)
        var current = [Float](repeating: 0, count: bins)
        var flux = [Float](repeating: 0, count: frames.frameCount(for: signal.count))
        frames.forEachFrame(of: signal) { index, magnitudes in
            for b in 0..<bins { current[b] = log1pf(1000 * magnitudes[b]) }
            if index > 0 {
                var sum: Float = 0
                for b in 0..<bins { sum += max(0, current[b] - previous[b]) }
                flux[index] = sum
            }
            swap(&previous, &current)
        }
        // Subtract a 0.4 s moving average and keep the positive part.
        let fps = sampleRate / Double(hop)
        let radius = Int(0.2 * fps)
        var prefix = [Float](repeating: 0, count: flux.count + 1)
        for i in 0..<flux.count { prefix[i + 1] = prefix[i] + flux[i] }
        var envelope = [Float](repeating: 0, count: flux.count)
        for i in 0..<flux.count {
            let lo = max(0, i - radius), hi = min(flux.count, i + radius + 1)
            envelope[i] = max(0, flux[i] - (prefix[hi] - prefix[lo]) / Float(hi - lo))
        }
        // Widen each onset (Gaussian, σ ≈ 10 ms) so integer lags and comb
        // positions do not miss narrow peaks between frames.
        let sigma = 0.01 * fps, kernelRadius = Int((3 * sigma).rounded(.up))
        let kernel = (-kernelRadius...kernelRadius).map { Float(exp(-0.5 * pow(Double($0) / sigma, 2))) }
        var smoothed = [Float](repeating: 0, count: envelope.count)
        for i in 0..<envelope.count where envelope[i] > 0 {
            for (k, w) in kernel.enumerated() {
                let j = i + k - kernelRadius
                if j >= 0 && j < smoothed.count { smoothed[j] += envelope[i] * w }
            }
        }
        return (smoothed, fps, frames.time(ofFrame: 0))
    }

    static func autocorrelation(_ x: [Float], maxLag: Int) -> [Float] {
        let n = x.count
        return (0...maxLag).map { lag in
            guard lag < n else { return 0 }
            var dot: Float = 0
            x.withUnsafeBufferPointer { p in vDSP_dotpr(p.baseAddress!, 1, p.baseAddress! + lag, 1, &dot, vDSP_Length(n - lag)) }
            return dot / Float(n - lag)
        }
    }

    /// Best comb phase (in frames) for a fractional period, its mean comb value, and the mean over all phases.
    static func bestPhase(_ e: [Float], period: Double) -> (phase: Double, score: Float, mean: Float) {
        var best = (phase: 0.0, score: -Float.infinity)
        var total: Float = 0
        let phases = Int(period.rounded(.up))
        for p in 0..<phases {
            var sum: Float = 0, count = 0
            var t = Double(p)
            while t < Double(e.count - 1) {
                let i = Int(t), f = Float(t - Double(i))
                sum += e[i] * (1 - f) + e[i + 1] * f
                count += 1
                t += period
            }
            let value = count > 0 ? sum / Float(count) : 0
            total += value
            if value > best.score { best = (Double(p), value) }
        }
        return (best.phase, best.score, total / Float(max(phases, 1)))
    }
}
