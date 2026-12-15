import Foundation

/// Major/minor triad recognition: chroma matched against triad templates,
/// smoothed with a Viterbi pass so short noise does not flip the chord.
public enum ChordEstimator {
    /// Penalty for changing chord between neighbouring frames (in cosine units).
    static let switchPenalty: Float = 0.35
    /// Frames quieter than this fraction of the loudest frame count as no chord.
    static let silenceRatio: Float = 0.02

    public static func estimate(_ signal: [Float], sampleRate: Double, beatTimes: [Double]?) -> [ChordSegment] {
        estimate(chroma: Chromagram(signal, sampleRate: sampleRate),
                 duration: Double(signal.count) / sampleRate, beatTimes: beatTimes)
    }

    static func estimate(chroma: Chromagram, duration: Double, beatTimes: [Double]?) -> [ChordSegment] {
        // Units: chroma frames, or beat intervals when a grid is given.
        var units: [(start: Double, end: Double, chroma: [Float])] = []
        if let beats = beatTimes?.filter({ $0 < duration }), !beats.isEmpty {
            let bounds = (beats.first! > 0.05 ? [0] : []) + beats + [duration]
            for (start, end) in zip(bounds, bounds.dropFirst()) where end > start {
                var sum = [Float](repeating: 0, count: 12)
                for (t, frame) in zip(chroma.times, chroma.frames) where t >= start && t < end {
                    for i in 0..<12 { sum[i] += frame[i] }
                }
                units.append((start, end, sum))
            }
        } else {
            let half = chroma.hopSeconds / 2
            for (t, frame) in zip(chroma.times, chroma.frames) {
                units.append((max(0, t - half), min(duration, t + half), frame))
            }
            if var first = units.first { first.start = 0; units[0] = first }
            if var last = units.last { last.end = duration; units[units.count - 1] = last }
        }
        guard !units.isEmpty else { return [] }

        let energies = units.map { $0.chroma.reduce(0, +) / Float(max($0.end - $0.start, 1e-6)) }
        let loudest = energies.max() ?? 0
        let templates = Chord.all.map { chord -> [Float] in
            var t = [Float](repeating: 0, count: 12)
            for pc in chord.pitchClasses { t[pc] = 1 / Float(3).squareRoot() }
            return t
        }
        let states = Chord.all.count + 1   // last state = no chord
        // Emission scores per unit.
        var emissions: [[Float]] = []
        var margins: [Float] = []
        for (unit, energy) in zip(units, energies) {
            var e = [Float](repeating: 0, count: states)
            let silent = loudest <= 0 || energy < silenceRatio * loudest
            if silent {
                e[states - 1] = 1
                margins.append(0)
            } else {
                let norm = unit.chroma.map { $0 * $0 }.reduce(0, +).squareRoot()
                for (s, t) in templates.enumerated() {
                    var dot: Float = 0
                    for i in 0..<12 { dot += unit.chroma[i] * t[i] }
                    e[s] = norm > 0 ? dot / norm : 0
                }
                e[states - 1] = 0.3
                let sorted = e.prefix(states - 1).sorted(by: >)
                margins.append(sorted[0] > 0 ? (sorted[0] - sorted[1]) / sorted[0] : 0)
            }
            emissions.append(e)
        }

        // Viterbi.
        var score = emissions[0]
        var back = [[Int]](repeating: [Int](repeating: 0, count: states), count: units.count)
        for t in 1..<units.count {
            let bestPrevious = score.indices.max { score[$0] < score[$1] }!
            var next = [Float](repeating: 0, count: states)
            for s in 0..<states {
                let stay = score[s], jump = score[bestPrevious] - switchPenalty
                if stay >= jump { next[s] = stay + emissions[t][s]; back[t][s] = s }
                else { next[s] = jump + emissions[t][s]; back[t][s] = bestPrevious }
            }
            score = next
        }
        var path = [Int](repeating: 0, count: units.count)
        path[units.count - 1] = score.indices.max { score[$0] < score[$1] }!
        for t in stride(from: units.count - 1, to: 0, by: -1) { path[t - 1] = back[t][path[t]] }

        // Merge runs into segments.
        var segments: [ChordSegment] = []
        var runStart = 0
        for t in 1...units.count where t == units.count || path[t] != path[runStart] {
            let state = path[runStart]
            let run = runStart..<t
            let chord: Chord? = state == states - 1 ? nil : Chord.all[state]
            let confidence = chord == nil ? 0 : Double(run.map { margins[$0] }.reduce(0, +) / Float(run.count))
            segments.append(ChordSegment(start: units[runStart].start, end: units[t - 1].end,
                                         chord: chord, confidence: min(1, confidence * 2)))
            runStart = t
        }
        return segments
    }
}
