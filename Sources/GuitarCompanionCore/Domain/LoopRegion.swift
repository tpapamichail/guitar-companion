import Foundation

/// An A–B practice loop, in seconds of song time.
public struct LoopRegion: Codable, Hashable, Sendable {
    public static let minimumDuration: TimeInterval = 0.25

    public let start: TimeInterval
    public let end: TimeInterval

    public init?(start: TimeInterval, end: TimeInterval) {
        guard start >= 0, end - start >= Self.minimumDuration else { return nil }
        self.start = start
        self.end = end
    }

    public var duration: TimeInterval { end - start }

    public func contains(_ time: TimeInterval) -> Bool { start <= time && time < end }
}

extension LoopRegion {
    public enum Edge: Sendable { case start, end }

    public func moving(_ edge: Edge, to time: Double, duration: Double) -> LoopRegion? {
        switch edge {
        case .start: LoopRegion(start: max(0, min(time, end - Self.minimumDuration)), end: end)
        case .end: LoopRegion(start: start, end: min(duration, max(time, start + Self.minimumDuration)))
        }
    }
}
