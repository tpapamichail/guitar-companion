import Foundation

/// One beat of the audible grid. The number holds until the next click,
/// while the short onset pulse decays in real time at every practice speed.
public struct MetronomeBeat: Equatable, Sendable {
    public let number: Int
    public let pulse: Double
    public let isCountingIn: Bool
    public var isDownbeat: Bool { number == 1 }

    static func at(_ elapsed: Double, bpm: Double, beatsPerBar: Int, barOffset: Int,
                   rate: Float, countingIn: Bool) -> MetronomeBeat? {
        guard elapsed >= 0, bpm > 0, beatsPerBar > 0, rate > 0 else { return nil }
        let beats = elapsed * bpm / 60
        let index = Int(floor(beats))
        let position = ((index - barOffset) % beatsPerBar + beatsPerBar) % beatsPerBar
        let seconds = (beats - Double(index)) * 60 / bpm / Double(rate)
        return MetronomeBeat(number: position + 1, pulse: max(0, 1 - seconds / 0.15), isCountingIn: countingIn)
    }
}

extension SongAnalysis {
    public func metronomeBeat(at time: Double, rate: Float = 1) -> MetronomeBeat? {
        MetronomeBeat.at(time - firstBeat, bpm: bpm, beatsPerBar: beatsPerBar, barOffset: barOffset,
                         rate: rate, countingIn: false)
    }
}
