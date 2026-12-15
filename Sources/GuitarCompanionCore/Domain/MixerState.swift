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
    /// Evens out loud and quiet vocal phrases during playback (the files are untouched).
    public var vocalLeveling = false
    /// Compensate for dips in the backing during singing, using the original vocal as a guide.
    public var stabilizeBacking = false

    public init(stems: [StemKind]) {
        channels = Dictionary(uniqueKeysWithValues: stems.map { ($0, ChannelState()) })
    }

    private enum CodingKeys: String, CodingKey { case channels, masterVolume, vocalLeveling, stabilizeBacking }

    public init(from decoder: Decoder) throws {
        let c = try decoder.container(keyedBy: CodingKeys.self)
        channels = try c.decode([StemKind: ChannelState].self, forKey: .channels)
        masterVolume = try c.decodeIfPresent(Float.self, forKey: .masterVolume) ?? 1
        stabilizeBacking = try c.decodeIfPresent(Bool.self, forKey: .stabilizeBacking) ?? false
        vocalLeveling = try c.decodeIfPresent(Bool.self, forKey: .vocalLeveling) ?? false
    }

    public var stems: [StemKind] { channels.keys.sorted() }

    /// Keep the guitar reachable even with only one strip above the fold.
    public var practiceOrder: [StemKind] {
        channels[.guitar] == nil ? stems : [.guitar] + stems.filter { $0 != .guitar }
    }

    public subscript(kind: StemKind) -> ChannelState {
        get { channels[kind] ?? ChannelState() }
        set { channels[kind] = newValue }
    }

    public var hasSolo: Bool { channels.values.contains { $0.isSoloed } }

    /// Whether mute/solo let this stem through, regardless of its volume.
    public func isRouted(_ kind: StemKind) -> Bool {
        let channel = self[kind]
        return !channel.isMuted && (!hasSolo || channel.isSoloed)
    }

    public func effectiveGain(for kind: StemKind) -> Float {
        isRouted(kind) ? min(max(self[kind].volume, 0), Self.maxVolume) : 0
    }
}
