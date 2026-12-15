/// A snapshot of the chord change the player will hear next.
public struct ChordGuide: Sendable {
    public struct Entry: Equatable, Sendable {
        public let chord: Chord
        public let isUncertain: Bool
    }

    public let current: Entry?
    public let next: Entry?
    /// Wall-clock seconds, including any remaining count-in.
    public let secondsRemaining: Double?
    /// Travels at a constant musical speed over the final four beats.
    public let progress: Double
    public let isOnset: Bool
    public let isCountingIn: Bool
}

extension SongAnalysis {
    /// Time and lead-in are measured in source seconds, including at reduced speed.
    public func chordGuide(at time: Double, loop: LoopRegion? = nil, rate: Float = 1,
                           transpose: Int = 0, leadIn: Double = 0, justStarted: Bool = false) -> ChordGuide {
        func entry(_ segment: ChordSegment?) -> ChordGuide.Entry? {
            guard let segment, let chord = segment.chord else { return nil }
            return ChordGuide.Entry(chord: chord.transposed(by: transpose), isUncertain: segment.isUncertain)
        }
        let current = chord(at: time)
        let speed = Double(rate > 0 ? rate : 1)
        let counting = leadIn > 0
        let upcoming: (segment: ChordSegment, delay: Double)?
        if counting, let current, current.chord != nil {
            upcoming = (current, 0)
        } else {
            upcoming = nextEntry(after: time, loop: loop)
        }
        let delay = upcoming.map { $0.delay + leadIn }
        let window = bpm > 0 ? 4 * beatPeriod : 2
        let progress = delay.map { max(0, 1 - $0 / window) } ?? 0

        var onset = false
        if !counting, let current, let chord = current.chord {
            let start = max(current.start, loop?.start ?? 0)
            let previous = loop.flatMap { start == $0.start ? $0.end : nil } ?? start
            onset = justStarted || (time >= start && time - start < 0.16 * speed
                                    && self.chord(at: previous.nextDown)?.chord != chord)
        }
        return ChordGuide(current: counting ? nil : entry(current), next: entry(upcoming?.segment),
                          secondsRemaining: delay.map { $0 / speed }, progress: progress,
                          isOnset: onset, isCountingIn: counting)
    }

    /// Keep a continuous chord across B → A. A rest ends the hold, even if
    /// the first chord after the rest has the same name.
    func nextEntry(after time: Double, loop: LoopRegion?) -> (segment: ChordSegment, delay: Double)? {
        var held = chord(at: time)?.chord
        var through = time
        func scan(from start: Double, until end: Double, offset: Double) -> (ChordSegment, Double)? {
            for segment in chords where segment.end > start {
                guard segment.start < end else { break }
                let entry = max(start, segment.start)
                if entry > through { held = nil }
                if let chord = segment.chord, chord != held {
                    return (segment, offset + (entry - start))
                }
                held = segment.chord
                through = segment.end
            }
            return nil
        }
        if let next = scan(from: time, until: loop?.end ?? .infinity, offset: 0) { return next }
        guard let loop, time < loop.end else { return nil }
        if through < loop.end { held = nil }
        through = loop.start
        return scan(from: loop.start, until: loop.end, offset: loop.end - time)
    }
}
