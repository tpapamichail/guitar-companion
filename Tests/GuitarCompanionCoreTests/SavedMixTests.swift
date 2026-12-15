import Foundation
import Testing
@testable import GuitarCompanionCore

@Suite struct SavedMixTests {
    @Test func savedMixRestoresChannelsAndMaster() {
        var mixer = MixerState(stems: [.vocals, .drums, .guitar])
        mixer[.guitar].isMuted = true
        mixer[.drums].volume = 1.4
        mixer[.vocals].pan = -0.3
        mixer.masterVolume = 0.8
        let saved = SavedMix(name: "No guitar, loud drums", mixer: mixer)
        let restored = MixerState(stems: [.vocals, .drums, .guitar]).applying(saved)
        #expect(restored == mixer)
    }

    @Test func applyingKeepsTheSongsStemSet() {
        // A mix saved with 6 stems applied after re-separating with 2 stems.
        var six = MixerState(stems: [.vocals, .drums, .bass, .guitar, .piano, .other])
        six[.vocals].volume = 0.5
        let restored = MixerState(stems: [.vocals, .instrumental]).applying(SavedMix(name: "x", mixer: six))
        #expect(restored.stems == [.vocals, .instrumental])
        #expect(restored[.vocals].volume == 0.5)
        #expect(restored[.instrumental] == ChannelState())
    }

    @Test func mixesPersistWithTheSongAndOldSongsDecode() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let db = dir.appendingPathComponent("l.sqlite")
        var song = sampleSong()
        song.mixes = [SavedMix(name: "Practice", mixer: MixerState(stems: [.vocals]))]
        try LibraryStore(databaseURL: db).upsert(song)
        #expect(try LibraryStore(databaseURL: db).allSongs().first?.mixes == song.mixes)

        let legacy = #"{"id":"6F1C2D3E-0000-4000-8000-000000000001","title":"Old","artist":"","album":"","durationSeconds":3,"sampleRate":44100,"sourceFileName":"source.wav","originalPath":"/x.wav","stems":{},"isFavorite":false,"dateImported":0}"#
        #expect(try JSONDecoder().decode(Song.self, from: Data(legacy.utf8)).mixes.isEmpty)
    }

    @Test func mixNamesAreNumberedSequentially() {
        var song = sampleSong()
        #expect(song.nextMixName(prefix: "Mix") == "Mix 1")
        song.mixes = [SavedMix(name: "Mix 1", mixer: MixerState(stems: []))]
        #expect(song.nextMixName(prefix: "Mix") == "Mix 2")
    }

    @Test func isolatingAStemSoloesItAtUnity() {
        var mixer = MixerState(stems: [.vocals, .drums, .bass])
        mixer[.bass].volume = 0.2
        mixer[.bass].isMuted = true
        let only = mixer.isolating(.bass)
        #expect(only.stems == [.vocals, .drums, .bass])
        #expect(only.effectiveGain(for: .bass) == 1)
        #expect(only.effectiveGain(for: .vocals) == 0 && only.effectiveGain(for: .drums) == 0)
        #expect(only.masterVolume == 1)
    }
}

@Suite struct ExportSelectionTests {
    let six = MixerState(stems: [.vocals, .drums, .bass, .guitar, .piano, .other])

    @Test func vocalsOnlyAndBackingIgnoreSolo() {
        var mixer = six
        mixer[.drums].isSoloed = true
        let vocals = ExportSelection.vocalsOnly.mixer(from: mixer)
        #expect(vocals.stems.filter { vocals.effectiveGain(for: $0) > 0 } == [.vocals])
        let backing = ExportSelection.withoutVocals.mixer(from: mixer)
        #expect(backing.stems.filter { backing.effectiveGain(for: $0) > 0 } == [.drums, .bass, .guitar, .piano, .other])
    }

    @Test func currentMixIsUnchangedAndStemIsIsolated() {
        var mixer = six
        mixer[.guitar].volume = 0.3
        #expect(ExportSelection.currentMix.mixer(from: mixer) == mixer)
        let guitar = ExportSelection.stem(.guitar).mixer(from: mixer)
        #expect(guitar.stems.filter { guitar.effectiveGain(for: $0) > 0 } == [.guitar])
        #expect(guitar.effectiveGain(for: .guitar) == 1)
    }

    @Test func fileNamesDescribeTheSelection() {
        #expect(ExportSelection.vocalsOnly.fileName(song: "Song", format: .flac, speed: 1) == "Song - Vocals.flac")
        #expect(ExportSelection.stem(.bass).fileName(song: "Song", format: .wav, speed: 1) == "Song - bass.wav")
        #expect(ExportSelection.currentMix.fileName(song: "Song", format: .mp3, speed: 0.75) == "Song - Mix (75%).mp3")
    }
}
