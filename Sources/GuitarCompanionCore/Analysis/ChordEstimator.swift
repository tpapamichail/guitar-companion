import Foundation

/// Match chroma against triads, suspensions and seventh chords,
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
        let units = analysisUnits(chroma: chroma, duration: duration, beatTimes: beatTimes)
        guard !units.isEmpty else { return [] }
        let emissions = emissionScores(units)
        let path = viterbi(emissions)
        let symbols = applyBass(to: path, units: units)

        // Merge runs into segments.
        var segments: [ChordSegment] = []
        var runStart = 0
        for t in 1...units.count where t == units.count || symbols[t] != symbols[runStart] {
            let run = runStart..<t
            let chord = symbols[runStart]
            // Compare the decoded state with its strongest rival, including
            // silence. A clean seventh can only beat its triad by about 0.1.
            let state = path[runStart]
            let scale: Float = chord?.quality.intervals.count == 4 ? 0.1 : 0.2
            var confidence = 0.0
            if chord != nil {
                for i in run {
                    let scores = emissions[i]
                    let rival = scores.indices.lazy.filter { $0 != state }.map { scores[$0] }.max() ?? 0
                    let gap = (scores[state] - rival) / Float(units[i].frameCount)
                    confidence += Double(min(1, max(0, gap / scale)))
                }
            }
            segments.append(ChordSegment(start: units[runStart].start, end: units[t - 1].end,
                                         chord: chord, confidence: confidence / Double(run.count)))
            runStart = t
        }
        return segments
    }

    private static let templates = Chord.all.map(\.pitchClasses)
    private static let states = Chord.all.count + 1   // last state = no chord

    /// A single frame or a beat interval when a grid is available.
    private struct Unit {
        var start: Double
        var end: Double
        let chroma: [Float]
        let frameCount: Int
        let bass: Int?
        let low: Set<Int>
    }

    private static func analysisUnits(chroma: Chromagram, duration: Double, beatTimes: [Double]?) -> [Unit] {
        var units: [Unit] = []
        if let beats = beatTimes?.filter({ $0 >= 0 && $0 < duration }), !beats.isEmpty {
            var index = 0
            for end in beats + [duration] {
                let first = index
                var sum = [Float](repeating: 0, count: 12)
                while index < chroma.times.count && chroma.times[index] < end {
                    let frame = chroma.frames[index]
                    for i in 0..<12 { sum[i] += frame[i] }
                    index += 1
                }
                // A partial beat without a frame is missing evidence, not silence.
                if index > first {
                    let notes = chroma.bassNotes[first..<index]
                    var votes = [Int](repeating: 0, count: 12)
                    for case let note? in notes { votes[note] += 1 }
                    let bass = votes.firstIndex { $0 * 5 >= notes.count * 3 }
                    var support = [Int](repeating: 0, count: 12)
                    for frame in chroma.lowNotes[first..<index] {
                        for note in frame { support[note] += 1 }
                    }
                    let low = Set(support.indices.filter { support[$0] * 2 >= notes.count })
                    units.append(Unit(start: units.last?.end ?? 0, end: end, chroma: sum,
                                      frameCount: index - first, bass: bass, low: low))
                }
            }
        } else {
            let half = chroma.hopSeconds / 2
            for (i, t) in chroma.times.enumerated() {
                units.append(Unit(start: max(0, t - half), end: min(duration, t + half), chroma: chroma.frames[i],
                                  frameCount: 1, bass: chroma.bassNotes[i], low: chroma.lowNotes[i]))
            }
        }
        if !units.isEmpty {
            units[0].start = 0
            units[units.count - 1].end = duration
        }
        return units
    }

    private static func emissionScores(_ units: [Unit]) -> [[Float]] {
        let energies = units.map { $0.chroma.reduce(0, +) / Float($0.frameCount) }
        let loudest = energies.max() ?? 0
        var emissions: [[Float]] = []

        for (unit, energy) in zip(units, energies) {
            var e = [Float](repeating: 0, count: states)
            let silent = loudest <= 0 || energy < silenceRatio * loudest
            if silent {
                e[states - 1] = 1
            } else {
                // Compress doubled notes so a quieter third can still decide the quality.
                let pitches = unit.chroma.map { $0.squareRoot() }
                let norm = unit.chroma.reduce(0, +).squareRoot()
                let strongest = pitches.max() ?? 0
                for (s, tones) in templates.enumerated() {
                    let chord = Chord.all[s]
                    var sum: Float = 0, weakest = strongest
                    for note in tones {
                        sum += pitches[note]
                        weakest = min(weakest, pitches[note])
                    }
                    var score = norm > 0 ? sum / (norm * Float(tones.count).squareRoot()) : 0
                    if tones.count == 4 {
                        // Require all four tones. Otherwise a triad plus a weak
                        // overtone can win merely by adding one more note.
                        // In maj7 and m7 the third's third harmonic also
                        // spells the seventh. Give those a higher threshold.
                        let likelyPartial = chord.quality != .dominantSeventh && !unit.low.contains(tones[3])
                        let penalty: Float = likelyPartial ? 0.06 : 0.025
                        score -= weakest < strongest * 0.4 ? 0.2 : penalty
                    } else if chord.quality == .sus2 || chord.quality == .sus4 {
                        // Dsus2 and Asus4 share all their notes. Prefer the
                        // reading supported by the bass.
                        let third = max(pitches[(chord.root + 3) % 12], pitches[(chord.root + 4) % 12])
                        score -= unit.bass == chord.root ? 0.02 : 0.14
                        if third > pitches[tones[1]] * 0.55 { score -= 0.12 }
                    }
                    e[s] = score
                }
                // Both a single pitch (0.58) and flat chroma (0.50) score below this.
                e[states - 1] = 0.68
            }
            // Accumulate one vote per frame, even when a beat pools several
            // frames. Otherwise the switch cost can swallow a one-beat chord.
            emissions.append(e.map { $0 * Float(unit.frameCount) })
        }
        return emissions
    }

    private static func viterbi(_ emissions: [[Float]]) -> [Int] {
        var score = emissions[0]
        var back = [[Int]](repeating: [Int](repeating: 0, count: states), count: emissions.count)
        for t in 1..<emissions.count {
            let bestPrevious = score.indices.max { score[$0] < score[$1] }!
            var next = [Float](repeating: 0, count: states)
            for s in 0..<states {
                let stay = score[s], jump = score[bestPrevious] - switchPenalty
                if stay >= jump { next[s] = stay + emissions[t][s]; back[t][s] = s }
                else { next[s] = jump + emissions[t][s]; back[t][s] = bestPrevious }
            }
            score = next
        }
        var path = [Int](repeating: 0, count: emissions.count)
        path[emissions.count - 1] = score.indices.max { score[$0] < score[$1] }!
        for t in stride(from: emissions.count - 1, to: 0, by: -1) { path[t - 1] = back[t][path[t]] }
        return path
    }

    private static func applyBass(to path: [Int], units: [Unit]) -> [Chord?] {
        // A held harmony can have several bass notes. Require a sustained
        // change before splitting a segment for a new slash symbol.
        var symbols = path.map { $0 == states - 1 ? nil : Chord.all[$0] }
        var start = 0
        for end in 1...units.count where end == units.count || path[end] != path[start]
            || units[end].bass != units[start].bass {
            if let chord = symbols[start] {
                let duration = units[end - 1].end - units[start].start
                if duration >= 0.3, let bass = units[start].bass {
                    let voicing = Chord(root: chord.root, quality: chord.quality, bass: bass)
                    for i in start..<end { symbols[i] = voicing }
                } else if duration < 0.3, start > 0, path[start - 1] == path[start] {
                    // Hold the previous bass through a passing note or an
                    // inconclusive frame at a transition.
                    for i in start..<end { symbols[i] = symbols[start - 1] }
                }
            }
            start = end
        }
        return symbols
    }
}
