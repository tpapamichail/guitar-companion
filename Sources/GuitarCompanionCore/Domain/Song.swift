import Foundation

public struct SeparationRecord: Codable, Hashable, Sendable {
    public var modelID: String
    public var modelName: String
    public var quality: QualityTier
    public var date: Date
    public var elapsedSeconds: Double

    public init(modelID: String, modelName: String, quality: QualityTier, date: Date, elapsedSeconds: Double) {
        self.modelID = modelID
        self.modelName = modelName
        self.quality = quality
        self.date = date
        self.elapsedSeconds = elapsedSeconds
    }
}

/// A song in the local library. File references are relative to the song's
/// own directory (see `AppPaths.songDirectory(for:)`), so the library can be moved.
public struct Song: Codable, Identifiable, Hashable, Sendable {
    public let id: UUID
    public var title: String
    public var artist: String
    public var album: String
    public var durationSeconds: Double
    public var sampleRate: Double
    /// Managed copy of the imported audio inside the song directory.
    public var sourceFileName: String
    /// Where the user imported the file from. Reference only; never modified.
    public var originalPath: String
    public var artworkFileName: String?
    public var stems: [StemKind: String] = [:]
    public var separation: SeparationRecord?
    public var mixer: MixerState?
    public var isFavorite = false
    public var dateImported: Date
    public var lastPracticed: Date?

    public init(id: UUID, title: String, artist: String, album: String, durationSeconds: Double,
                sampleRate: Double, sourceFileName: String, originalPath: String,
                artworkFileName: String? = nil, dateImported: Date) {
        self.id = id
        self.title = title
        self.artist = artist
        self.album = album
        self.durationSeconds = durationSeconds
        self.sampleRate = sampleRate
        self.sourceFileName = sourceFileName
        self.originalPath = originalPath
        self.artworkFileName = artworkFileName
        self.dateImported = dateImported
    }

    public var hasStems: Bool { !stems.isEmpty }
}
