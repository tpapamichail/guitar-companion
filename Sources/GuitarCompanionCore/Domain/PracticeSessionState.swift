import Foundation

/// Transient state retained while replacing the stems of the selected song.
public struct PlaybackBookmark: Sendable {
    public let songID: UUID
    public let position: TimeInterval
    public let loop: LoopRegion?
    public let wasPlaying: Bool

    public init(songID: UUID, position: TimeInterval, loop: LoopRegion?, wasPlaying: Bool) {
        self.songID = songID
        self.position = position
        self.loop = loop
        self.wasPlaying = wasPlaying
    }

    public func canRestore(selection: Song?) -> Bool {
        selection?.id == songID && selection?.hasStems == true
    }
}

public enum RecordingBlock: Sendable {
    case noSong, loop, saving

    public static func reason(loaded: Bool, looping: Bool, saving: Bool) -> Self? {
        if !loaded { return .noSong }
        if looping { return .loop }
        return saving ? .saving : nil
    }
}
