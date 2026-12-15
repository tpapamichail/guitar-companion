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
    public var loops: [SavedLoop] = []
    public var practice = PracticeSettings()
    public var mixes: [SavedMix] = []
    public var analysis: SongAnalysis?
    /// Original editable LRC or plain text, independent of the current separation.
    public var lyrics: String?
    /// Guitar recordings aligned to the song, newest last.
    public var takes: [Take] = []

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

    public var stemSummary: [StemKind] { stems.keys.sorted() }
    public var hasStems: Bool { !stems.isEmpty }

    /// Folder (relative to the song directory) holding the current stems.
    public var stemsFolder: String? {
        stems.values.sorted().first.map { ($0 as NSString).deletingLastPathComponent }
    }

    /// Tolerates documents written by earlier versions (missing newer keys).
    public init(from decoder: Decoder) throws {
        let c = try decoder.container(keyedBy: CodingKeys.self)
        id = try c.decode(UUID.self, forKey: .id)
        title = try c.decode(String.self, forKey: .title)
        artist = try c.decode(String.self, forKey: .artist)
        album = try c.decode(String.self, forKey: .album)
        durationSeconds = try c.decode(Double.self, forKey: .durationSeconds)
        sampleRate = try c.decode(Double.self, forKey: .sampleRate)
        sourceFileName = try c.decode(String.self, forKey: .sourceFileName)
        originalPath = try c.decode(String.self, forKey: .originalPath)
        artworkFileName = try c.decodeIfPresent(String.self, forKey: .artworkFileName)
        stems = try c.decodeIfPresent([StemKind: String].self, forKey: .stems) ?? [:]
        separation = try c.decodeIfPresent(SeparationRecord.self, forKey: .separation)
        mixer = try c.decodeIfPresent(MixerState.self, forKey: .mixer)
        isFavorite = try c.decodeIfPresent(Bool.self, forKey: .isFavorite) ?? false
        dateImported = try c.decode(Date.self, forKey: .dateImported)
        lastPracticed = try c.decodeIfPresent(Date.self, forKey: .lastPracticed)
        loops = try c.decodeIfPresent([SavedLoop].self, forKey: .loops) ?? []
        practice = try c.decodeIfPresent(PracticeSettings.self, forKey: .practice) ?? PracticeSettings()
        mixes = try c.decodeIfPresent([SavedMix].self, forKey: .mixes) ?? []
        lyrics = try c.decodeIfPresent(String.self, forKey: .lyrics)
        analysis = try c.decodeIfPresent(SongAnalysis.self, forKey: .analysis)
        takes = try c.decodeIfPresent([Take].self, forKey: .takes) ?? []
    }
}
