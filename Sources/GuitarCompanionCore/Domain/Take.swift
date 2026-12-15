import Foundation

/// A guitar recording stored as a song-length file aligned to the stems.
public struct Take: Codable, Identifiable, Hashable, Sendable {
    public let id: UUID
    public var name: String
    /// Relative to the song directory, e.g. "takes/<id>.wav".
    public var fileName: String
    public var date: Date
    /// Song time (s) covered by the recording.
    public var start: Double
    public var end: Double
    /// Practice speed it was recorded at.
    public var rate: Double
    public var volume: Float = 1
    public var isMuted = false

    public init(id: UUID, name: String, fileName: String, date: Date, start: Double, end: Double, rate: Double) {
        self.id = id
        self.name = name
        self.fileName = fileName
        self.date = date
        self.start = start
        self.end = end
        self.rate = rate
    }

    /// Gain the player applies.
    public var effectiveVolume: Float { isMuted ? 0 : max(0, volume) }

    public init(from decoder: Decoder) throws {
        let c = try decoder.container(keyedBy: CodingKeys.self)
        id = try c.decode(UUID.self, forKey: .id)
        name = try c.decode(String.self, forKey: .name)
        fileName = try c.decode(String.self, forKey: .fileName)
        date = try c.decode(Date.self, forKey: .date)
        start = try c.decodeIfPresent(Double.self, forKey: .start) ?? 0
        end = try c.decodeIfPresent(Double.self, forKey: .end) ?? 0
        rate = try c.decodeIfPresent(Double.self, forKey: .rate) ?? 1
        volume = try c.decodeIfPresent(Float.self, forKey: .volume) ?? 1
        isMuted = try c.decodeIfPresent(Bool.self, forKey: .isMuted) ?? false
    }
}
