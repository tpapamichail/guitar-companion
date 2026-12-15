import Foundation

public struct SavedLoop: Codable, Hashable, Identifiable, Sendable {
    public var id: UUID
    public var name: String
    public var region: LoopRegion

    public init(id: UUID = UUID(), name: String, region: LoopRegion) {
        self.id = id
        self.name = name
        self.region = region
    }
}

/// Per-song practice settings restored when the song is reopened.
public struct PracticeSettings: Codable, Hashable, Sendable {
    public var rate: Float = 1
    public var pitchSemitones: Float = 0
    public var metronome = false
    /// Bars counted in before playback (0 = off).
    public var countInBars = 0
    public var clickVolume: Float = 0.8

    public init(rate: Float = 1, pitchSemitones: Float = 0) {
        self.rate = rate
        self.pitchSemitones = pitchSemitones
    }

    /// Tolerates documents written before newer settings existed.
    public init(from decoder: Decoder) throws {
        let c = try decoder.container(keyedBy: CodingKeys.self)
        rate = try c.decodeIfPresent(Float.self, forKey: .rate) ?? 1
        pitchSemitones = try c.decodeIfPresent(Float.self, forKey: .pitchSemitones) ?? 0
        metronome = try c.decodeIfPresent(Bool.self, forKey: .metronome) ?? false
        countInBars = try c.decodeIfPresent(Int.self, forKey: .countInBars) ?? 0
        clickVolume = try c.decodeIfPresent(Float.self, forKey: .clickVolume) ?? 0.8
    }
}

/// A named mixer setting the user saved for a song.
public struct SavedMix: Codable, Hashable, Identifiable, Sendable {
    public var id: UUID
    public var name: String
    public var channels: [StemKind: ChannelState]
    public var masterVolume: Float
    // Older saved mixes lack these settings.
    public var stabilizeBacking: Bool?
    public var vocalLeveling: Bool?

    public init(id: UUID = UUID(), name: String, mixer: MixerState) {
        self.id = id
        self.name = name
        self.channels = mixer.channels
        self.masterVolume = mixer.masterVolume
        self.stabilizeBacking = mixer.stabilizeBacking
        self.vocalLeveling = mixer.vocalLeveling
    }
}

extension MixerState {
    /// This mixer with a saved mix applied; stems the mix does not know keep their defaults.
    public func applying(_ mix: SavedMix) -> MixerState {
        var result = MixerState(stems: stems)
        for kind in stems { result[kind] = mix.channels[kind] ?? ChannelState() }
        result.masterVolume = mix.masterVolume
        result.stabilizeBacking = mix.stabilizeBacking ?? false
        result.vocalLeveling = mix.vocalLeveling ?? false
        return result
    }

    /// Only `kind`, at unity gain: used to export single stems.
    public func isolating(_ kind: StemKind) -> MixerState {
        var result = MixerState(stems: stems)
        for other in stems where other != kind { result[other].isMuted = true }
        return result
    }
}

extension Song {
    public func nextLoopName(prefix: String) -> String {
        Self.nextName(prefix: prefix, used: loops.map(\.name))
    }

    public func nextMixName(prefix: String) -> String {
        Self.nextName(prefix: prefix, used: mixes.map(\.name))
    }

    public func nextTakeName(prefix: String) -> String {
        Self.nextName(prefix: prefix, used: takes.map(\.name))
    }

    private static func nextName(prefix: String, used names: [String]) -> String {
        let used = Set(names)
        var n = 1
        while used.contains("\(prefix) \(n)") { n += 1 }
        return "\(prefix) \(n)"
    }
}
