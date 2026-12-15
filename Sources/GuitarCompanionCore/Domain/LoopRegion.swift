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
}
