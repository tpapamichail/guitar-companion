import Foundation

public struct ChannelState: Codable, Hashable, Sendable {
    public var volume: Float = 1
    public var pan: Float = 0
    public var isMuted = false
    public var isSoloed = false

    public init() {}
}

/// Pure mixer model: volume, pan, mute and solo per stem.
/// The audio engine applies `effectiveGain(for:)`; it never re-implements the rules.
public struct MixerState: Codable, Hashable, Sendable {
    public static let maxVolume: Float = 2   // +6 dB headroom per stem

    public var channels: [StemKind: ChannelState]
    public var masterVolume: Float = 1

    public init(stems: [StemKind]) {
        channels = Dictionary(uniqueKeysWithValues: stems.map { ($0, ChannelState()) })
    }

    public var stems: [StemKind] { channels.keys.sorted() }

    public subscript(kind: StemKind) -> ChannelState {
        get { channels[kind] ?? ChannelState() }
        set { channels[kind] = newValue }
    }

    public var hasSolo: Bool { channels.values.contains { $0.isSoloed } }

    public func effectiveGain(for kind: StemKind) -> Float {
        let channel = self[kind]
        if channel.isMuted { return 0 }
        if hasSolo && !channel.isSoloed { return 0 }
        return min(max(channel.volume, 0), Self.maxVolume)
    }
}
