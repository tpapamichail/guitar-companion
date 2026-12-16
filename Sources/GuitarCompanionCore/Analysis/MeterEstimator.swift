import Foundation
import Accelerate

/// Fit recurring accent patterns to the tracked pulse and its subdivisions.
/// Phase is searched separately for each pattern so the song can have a pickup.
enum MeterEstimator {
    private struct Match {
        let meter: Meter
        let offset: Int
        let division: Int
        let score: Double
    }

    static func estimate(beats: [Double], drums: [Float], bass: [Float]?, sampleRate: Double,
                         chords: [ChordSegment]) -> MeterEstimate? {
        guard beats.count >= 6, sampleRate > 0, !drums.isEmpty else { return nil }
        let duration = Double(drums.count) / sampleRate
        let period = (beats.last! - beats[0]) / Double(beats.count - 1)
        var matches: [Match] = []
        for division in 1...3 where period / Double(division) >= 0.12 {
            let times = subdivide(beats, division: division, duration: duration)
            guard !times.isEmpty else { continue }
            let leading = times.firstIndex(of: beats[0]) ?? 0
            var accents = attacks(drums, at: times, rate: sampleRate)
            let low = bass.map { attacks($0, at: times, rate: sampleRate) }
            var chordIndex = 0
            var innerHits = 0
            for i in times.indices {
                if let low { accents[i] += 0.65 * low[i] }
                if (i - leading) % division != 0 && accents[i] > 0.12 { innerHits += 1 }
                // A harmonic change supports a downbeat, but the first chord
                // and rests do not identify the phase.
                while chordIndex < chords.count && chords[chordIndex].start < times[i] - 0.055 { chordIndex += 1 }
                if chordIndex > 0, chordIndex < chords.count, chords[chordIndex].chord != nil,
                   chords[chordIndex].start <= times[i] + 0.055 {
                    accents[i] += 0.3 * chords[chordIndex].confidence
                }
            }
            if division > 1 && innerHits * 2 < times.count - beats.count { continue }
            let mean = accents.reduce(0, +) / Double(accents.count)
            let centered = accents.map { $0 - mean }
            let energy = centered.reduce(0) { $0 + $1 * $1 }
            guard energy > 0.0025 * Double(times.count) else { continue }
            for meter in Meter.allCases {
                let n = meter.units
                guard times.count >= 3 * n else { continue }
                if division > 1, meter.denominator == 4, period / Double(division) < 60 / TempoEstimator.maxBPM { continue }
                let secondary = meter.groupStarts
                let pattern = (0..<n).map { $0 == 0 ? 1.0 : secondary.contains($0) ? 0.5 : 0.0 }
                // Fold only after centering. The denominator retains variation
                // across bars, so a single loud fill cannot create a strong match.
                var folded = [Double](repeating: 0, count: n)
                for i in centered.indices { folded[i % n] += centered[i] }
                // A smaller accent on beat three is common in four. Compare
                // both templates before deciding this is a two-beat cycle.
                let patterns = meter == .fourFour ? [pattern, [1, 0, 0.55, 0]] : [pattern]
                for offset in 0..<n {
                    let score = patterns.map {
                        correlation($0, offset: offset, folded: folded, count: times.count, energy: energy)
                    }.max()!
                    // A slight strong/weak alternation alone is also compatible
                    // with four. Do not assign a confident two-beat bar to it.
                    if meter == .twoFour && (score < 0.85 || abs(folded[0] - folded[1]) * 2 < 0.3 * Double(times.count)) {
                        continue
                    }
                    matches.append(Match(meter: meter, offset: offset, division: division, score: score))
                }
            }
        }
        matches.sort { $0.score > $1.score }
        guard let top = matches.first, top.score >= 0.4 else { return nil }
        // A pulse alone can fit 2/4 as well as a dotted pulse fits 6/8.
        // For the same bar length, prefer a near-tied compound pattern that
        // also explains the measured attacks between pulses.
        var best = top
        var margin = top.score - (matches.dropFirst().first?.score ?? 0)
        if top.division == 1, let compound = matches.first(where: {
            $0.division == 3 && $0.score >= max(0.4, top.score - 0.001)
                && $0.meter.groups.count == top.meter.units && $0.meter.groups.allSatisfy { $0 == 3 }
        }) {
            best = compound
            margin = 0
        }
        let confidence = min(1, best.score * (0.4 + min(0.6, 4 * margin)))
        return MeterEstimate(meter: best.meter, offset: best.offset, division: best.division, confidence: confidence)
    }

    private static func correlation(_ pattern: [Double], offset: Int, folded: [Double],
                                    count: Int, energy: Double) -> Double {
        let n = pattern.count
        var dot = 0.0, sum = 0.0, squares = 0.0
        for i in 0..<n {
            let value = pattern[(i + n - offset) % n]
            let repeats = Double((count + n - 1 - i) / n)
            dot += value * folded[i]
            sum += value * repeats
            squares += value * value * repeats
        }
        return dot / sqrt(energy * (squares - sum * sum / Double(count)))
    }

    static func subdivide(_ beats: [Double], division: Int, duration: Double) -> [Double] {
        guard division > 1, beats.count > 1 else { return beats }
        var times: [Double] = []
        times.reserveCapacity(beats.count * division)
        let firstStep = (beats[1] - beats[0]) / Double(division)
        for k in (1..<division).reversed() {
            let time = beats[0] - firstStep * Double(k)
            if time >= -0.015 { times.append(max(0, time)) }
        }
        for i in beats.indices {
            let j = min(i, beats.count - 2)
            let step = (beats[j + 1] - beats[j]) / Double(division)
            for k in 0..<division {
                let time = beats[i] + Double(k) * step
                if time < duration { times.append(time) }
            }
        }
        return times
    }

    /// Compare short RMS windows around each onset to the preceding sustain.
    /// Scale stems independently so the mix level cannot decide the meter.
    private static func attacks(_ signal: [Float], at times: [Double], rate: Double) -> [Double] {
        func rms(_ time: Double) -> Double {
            let start = max(0, Int(time * rate))
            let end = min(signal.count, Int((time + 0.055) * rate))
            guard end > start else { return 0 }
            let full = Double(vDSP.rootMeanSquare(signal[start..<end]))
            // Block averages retain kick fundamentals and attenuate sharp
            // snare and hi-hat attacks. Keep broadband evidence for other drums.
            let block = max(1, Int(rate * 0.003))
            var energy = 0.0
            let count = (end - start) / block
            guard count > 0 else { return full }
            for i in 0..<count {
                let from = start + i * block
                let low = Double(vDSP.mean(signal[from..<(from + block)]))
                energy += low * low
            }
            return max(full, 3 * sqrt(energy / Double(count)))
        }
        let levels = times.map { max(0, rms($0 - 0.012) - rms($0 - 0.075)) }
        let sorted = levels.sorted()
        let scale = max(sorted.last! * 0.25, sorted[sorted.count * 95 / 100], 1e-6)
        return levels.map { min(1.2, $0 / scale) }
    }
}
