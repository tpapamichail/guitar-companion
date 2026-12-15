import Foundation

/// Track a changing pulse in the same smoothed onset envelope as the global
/// tempo estimate. All periods and positions are in envelope frames until export.
enum BeatTracker {
    static func track(_ envelope: [Float], fps: Double, offset: Double, duration: Double) -> TempoEstimate? {
        let peaks = envelope.indices.dropFirst().dropLast().filter {
            envelope[$0] > envelope[$0 - 1] && envelope[$0] >= envelope[$0 + 1]
        }
        let strengths = peaks.map { envelope[$0] }.sorted()
        guard strengths.count >= 6, let loudest = strengths.last, loudest > 0 else { return nil }
        // Limit the influence of an isolated loud crash or a quiet noise floor.
        let reference = max(loudest * 0.1, strengths[strengths.count * 9 / 10])
        var evidence = [Double](repeating: 0, count: envelope.count)
        for i in peaks where envelope[i] >= reference * 0.12 {
            evidence[i] = min(1.5, Double(envelope[i] / reference))
        }

        let hop = Int((2 * fps).rounded())
        guard let periods = localPeriods(envelope, fps: fps, hop: hop) else { return nil }
        var score = [Double](repeating: 0, count: envelope.count)
        var previous = [Int](repeating: -1, count: envelope.count)
        var end = 0
        var endScore = 0.0
        for i in envelope.indices {
            let k = i / hop
            let fraction = Double(i % hop) / Double(hop)
            let period = periods[k] + fraction * (periods[min(k + 1, periods.count - 1)] - periods[k])
            // A zero-evidence frame can carry the pulse across a missing hit.
            // Quadratic timing cost distributes the gap over its missing beats.
            let minLag = Int(period * 0.65), maxLag = Int(period * 1.4)
            let weight = 8 / (period * period)
            if i >= minLag {
                for j in max(0, i - maxLag)...(i - minLag) {
                    let delta = Double(i - j) - period
                    let candidate = score[j] - weight * delta * delta
                    if candidate > score[i] {
                        score[i] = candidate
                        previous[i] = j
                    }
                }
            }
            score[i] += evidence[i]
            // Without a following beat to confirm a tempo change, favour
            // an on-time ending over a weak pickup in the final fill.
            guard evidence[i] > 0 else { continue }
            let delta = previous[i] < 0 ? 0 : Double(i - previous[i]) - period
            let terminal = score[i] - 2 * weight * delta * delta
            if terminal > endScore {
                end = i
                endScore = terminal
            }
        }

        var path: [Double] = []
        var hits = 0
        var strength = 0.0
        while end >= 0 {
            path.append(Double(end) / fps + offset)
            if evidence[end] > 0 {
                hits += 1
                strength += Double(envelope[end])
            }
            end = previous[end]
        }
        guard hits >= 6, hits * 2 >= path.count, Double(hits) >= duration * 0.5 else { return nil }
        path.reverse()

        // Extend across drum-free intros and tails at the nearest reliable tempo.
        let span = 4
        let firstPeriod = (path[span] - path[0]) / Double(span)
        let lastPeriod = (path.last! - path[path.count - 1 - span]) / Double(span)
        var intro: [Double] = []
        var time = path[0] - firstPeriod
        while time >= -0.015 {
            intro.append(max(0, time))
            time -= firstPeriod
        }
        time = path.last! + lastPeriod
        while time < duration - 0.015 {
            path.append(time)
            time += lastPeriod
        }
        let beats = intro.reversed() + path
        let mean = Double(envelope.reduce(0, +)) / Double(envelope.count)
        let contrast = max(0, 1 - mean / (strength / Double(hits)))
        let confidence = contrast * Double(hits) / Double(beats.count)
        guard confidence >= 0.3 else { return nil }
        let bpm = 60 * Double(beats.count - 1) / (beats.last! - beats[0])
        return TempoEstimate(bpm: bpm, confidence: confidence, firstBeat: beats[0], beats: beats)
    }

    /// Compare short overlapping windows. A smooth path through their
    /// autocorrelations resists half/double-tempo jumps during fills.
    private static func localPeriods(_ envelope: [Float], fps: Double, hop: Int) -> [Double]? {
        let lags = Int(60 * fps / TempoEstimator.maxBPM)...Int(60 * fps / TempoEstimator.minBPM)
        let periods = lags.map { Double($0) }
        let prior = periods.map { exp(-0.5 * pow(log2(60 * fps / $0 / 120), 2)) }
        var scores = periods.map { _ in 0.0 }
        var back: [[Int]] = []
        for center in stride(from: 0, to: envelope.count, by: hop) {
            let radius = Int(3 * fps)
            let window = Array(envelope[max(0, center - radius)..<min(envelope.count, center + radius)])
            let r = TempoEstimator.autocorrelation(window, maxLag: lags.upperBound * 2)
            // Remove the baseline correlation of a nonnegative envelope.
            // Noise has high energy but no repeatable pulse.
            let mean = window.reduce(0, +) / Float(window.count)
            let baseline = mean * mean
            var next = scores
            var links = Array(periods.indices)
            for i in periods.indices {
                let lag = i + lags.lowerBound
                for j in periods.indices {
                    let change = (periods[j] - periods[i]) / periods[i]
                    let value = scores[j] - 3 * change * change
                    if value > next[i] {
                        next[i] = value
                        links[i] = j
                    }
                }
                if r[0] > baseline {
                    let support = (r[lag] - baseline) + 0.5 * (r[2 * lag] - baseline)
                    next[i] += prior[i] * Double(support / (r[0] - baseline))
                }
            }
            scores = next
            back.append(links)
        }
        var index = scores.indices.max { scores[$0] < scores[$1] }!
        guard scores[index] / Double(back.count) > 0.2 else { return nil }
        var result: [Double] = []
        for links in back.reversed() {
            result.append(periods[index])
            index = links[index]
        }
        return result.reversed()
    }
}
