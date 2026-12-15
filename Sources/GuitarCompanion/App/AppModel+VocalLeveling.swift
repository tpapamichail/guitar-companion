import Foundation
import GuitarCompanionCore

extension AppModel {
    /// Turns vocal leveling on or off for the loaded song (saved with its mix).
    func setVocalLeveling(_ on: Bool) {
        guard let id = loadedSongID, let song = songs.first(where: { $0.id == id }),
              song.stems[.vocals] != nil else { return }
        updateMixer { $0.vocalLeveling = on }
        playVocals(leveled: on, for: song)
    }

    /// Switches the vocals lane between the stem and its leveled copy,
    /// rendering the copy on first use. Playback position is kept.
    func playVocals(leveled: Bool, for song: Song) {
        Task {
            do {
                let url: URL
                if leveled {
                    isLevelingVocals = true
                    defer { isLevelingVocals = false }
                    url = try await manager.leveledVocals(for: song)
                } else {
                    guard let stem = manager.stemURLs(for: song)[.vocals] else { return }
                    url = stem
                }
                // The user may have switched song or setting while rendering.
                guard loadedSongID == song.id, mixer?.vocalLeveling == leveled else { return }
                try player.replaceStem(.vocals, with: url)
            } catch {
                if loadedSongID == song.id { updateMixer { $0.vocalLeveling = false } }
                show(error)
            }
        }
    }
}
