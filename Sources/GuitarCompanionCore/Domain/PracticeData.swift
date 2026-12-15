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

    public init(rate: Float = 1, pitchSemitones: Float = 0) {
        self.rate = rate
        self.pitchSemitones = pitchSemitones
    }
}

extension Song {
    public func nextLoopName(prefix: String) -> String {
        let used = Set(loops.map(\.name))
        var n = 1
        while used.contains("\(prefix) \(n)") { n += 1 }
        return "\(prefix) \(n)"
    }
}
