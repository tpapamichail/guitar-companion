import Foundation

/// Tempo from tapped beats: the mean interval of the last taps; a pause
/// longer than two seconds starts a new measurement.
public struct TapTempo: Sendable {
    private var taps: [Double] = []
    static let resetAfter = 2.0
    static let window = 8

    public init() {}

    /// Registers a tap (seconds, any monotonic clock); returns BPM from the third tap on.
    public mutating func tap(at time: Double) -> Double? {
        if let last = taps.last, time - last > Self.resetAfter || time <= last { taps.removeAll() }
        taps.append(time)
        if taps.count > Self.window { taps.removeFirst(taps.count - Self.window) }
        guard taps.count >= 3 else { return nil }
        let interval = (taps.last! - taps.first!) / Double(taps.count - 1)
        return 60 / interval
    }
}
