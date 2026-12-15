import Foundation
import Testing
@testable import GuitarCompanionCore

struct PracticeExperienceTests {
    @Test func takeBackupIsIndependentAndNeverOverwrites() throws {
        let root = try makeTempDir()
        defer { try? FileManager.default.removeItem(at: root) }
        let paths = AppPaths(root: root)
        try paths.createDirectories()
        let library = LibraryManager(store: try LibraryStore(databaseURL: paths.database), paths: paths)
        var song = sampleSong(title: "../Demo")
        for _ in 0..<2 {
            let id = UUID()
            let url = try library.newTakeURL(for: song, id: id)
            try writeTone(to: url)
            song.takes.append(Take(id: id, name: "Chorus / 1", fileName: library.relativeTakePath(id),
                                   date: Date(), start: 0, end: 1, rate: 1))
        }
        try library.store.upsert(song)
        #expect(throws: (any Error).self) {
            try library.backupTakes(of: song, in: paths.songDirectory(for: song.id))
        }
        let first = try library.backupTakes(of: song, in: root)
        let second = try library.backupTakes(of: song, in: root)
        #expect(first != second)
        #expect(first.deletingLastPathComponent().standardizedFileURL == root.standardizedFileURL)
        var stale = song
        stale.takes.removeLast()
        #expect(throws: (any Error).self) { try library.delete(stale) }
        try FileManager.default.removeItem(at: library.newTakeURL(for: song, id: song.takes[0].id))
        #expect(throws: (any Error).self) { try library.backupTakes(of: song, in: root) }
        #expect(try library.store.allSongs() == [song])
        try library.delete(song)
        let files = try FileManager.default.contentsOfDirectory(at: first, includingPropertiesForKeys: nil)
        #expect(files.filter { $0.pathExtension == "wav" }.count == 2)
        for file in files { #expect(try Data(contentsOf: file).count > 0) }
    }

    @Test func clearingFiltersRetainsSort() {
        var query = LibraryQuery(section: .favorites, search: "   ", sort: .artist, artist: "Band")
        #expect(query.isFiltered)
        query.clearFilters()
        #expect(query == LibraryQuery(sort: .artist))
        query.search = "  "
        #expect(!query.isFiltered)
        query.search = "missing"
        #expect(query.isFiltered)
    }

    @Test func interruptedSeparationOnlyRestoresSameSongWithStems() {
        var song = sampleSong()
        let bookmark = PlaybackBookmark(songID: song.id, position: 1.5, loop: LoopRegion(start: 1, end: 2), wasPlaying: true)
        #expect(!bookmark.canRestore(selection: song))
        song.stems = [.vocals: "v.wav"]
        #expect(bookmark.canRestore(selection: song))
        #expect(!bookmark.canRestore(selection: nil))
        var another = sampleSong()
        another.stems = song.stems
        #expect(!bookmark.canRestore(selection: another))
    }

    @Test func recordingAvailabilityExplainsLoop() {
        #expect(RecordingBlock.reason(loaded: true, looping: true, saving: false) == .loop)
        #expect(RecordingBlock.reason(loaded: true, looping: false, saving: false) == nil)
        #expect(RecordingBlock.reason(loaded: true, looping: false, saving: true) == .saving)
        #expect(RecordingBlock.reason(loaded: false, looping: false, saving: false) == .noSong)
    }
}

extension PracticeExperienceTests {
    @Test func practiceTempoAndChordFollowCorrectionsAndLoop() {
        var analysis = SongAnalysis(stemsFolder: "a", detectedBPM: 120, bpmConfidence: 0.9,
                                    detectedFirstBeat: 0, detectedKey: nil, keyConfidence: 0,
                                    chords: [ChordSegment(start: 0, end: 2, chord: Chord(root: 0, isMinor: false), confidence: 0.2),
                                             ChordSegment(start: 2, end: 4, chord: Chord(root: 7, isMinor: false), confidence: 0.9),
                                             ChordSegment(start: 4, end: 6, chord: Chord(root: 5, isMinor: false), confidence: 0.9)])
        #expect(analysis.practiceBPM(rate: 0.75) == 90)
        analysis.bpmOverride = 100
        #expect(analysis.practiceBPM(rate: 1.25) == 125)
        #expect(analysis.nextChord(after: 3, loop: nil)?.chord?.name == "F")
        #expect(analysis.nextChord(after: 3, loop: LoopRegion(start: 1, end: 4))?.chord?.name == "C")
        #expect(analysis.nextChord(after: 3, loop: LoopRegion(start: 2, end: 4)) == nil)
        #expect(analysis.chords[0].isUncertain)
        #expect(!analysis.chords[1].isUncertain)
    }

    @Test func draggingLoopHandlesClampsToSongAndKeepsOppositeEnd() throws {
        let loop = try #require(LoopRegion(start: 10, end: 15))
        #expect(loop.moving(.start, to: -1, duration: 20) == LoopRegion(start: 0, end: 15))
        #expect(loop.moving(.end, to: 25, duration: 20) == LoopRegion(start: 10, end: 20))
        #expect(loop.moving(.end, to: 1, duration: 20)?.duration == LoopRegion.minimumDuration)
        #expect(loop.moving(.start, to: 18, duration: 20)?.duration == LoopRegion.minimumDuration)
    }

    @Test func quickMixChoicesRespectAvailableTracks() {
        #expect(PracticePreset.quickMixes(for: [.vocals, .guitar, .drums]) == [.originalMix, .guitarPractice, .guitarSolo])
        #expect(PracticePreset.quickMixes(for: [.vocals, .instrumental]) == [.originalMix, .withoutVocals, .vocalsOnly])
        #expect(PracticePreset.quickMixes(for: [.vocals, .bass, .drums, .other]) == [.originalMix, .rhythmSection, .vocalsOnly])
    }
}

extension PracticeExperienceTests {
    @Test func goalsPickModeAndAudibleTracks() {
        let selection = ModelSelection(models: [
            ModelSelectionTests().model("guitar", .band6, [.balanced]),
            ModelSelectionTests().model("backing", .vocals, [.balanced, .max]),
            ModelSelectionTests().model("drums", .band4, [.fast, .max])
        ])
        #expect(selection.availableGoals.first == .playAlong)
        #expect(PracticeGoal.playAlong.mode == .band6)
        #expect(PracticeGoal.studyGuitar.mode == .band6)
        #expect(PracticeGoal.rhythm.mode == .band4)
        #expect(PracticeGoal.backing.mode == .vocals)
        #expect(PracticeGoal.playAlong.preset == .guitarPractice)
        #expect(PracticeGoal.studyGuitar.preset == .guitarSolo)
        #expect(PracticeGoal.rhythm.preset == .rhythmSection)
        let mix = PracticeGoal.backing.preset.apply(to: MixerState(stems: [.vocals, .instrumental]))
        #expect(!mix.isRouted(.vocals) && mix.isRouted(.instrumental))
        let limited = ModelSelection(models: [ModelSelectionTests().model("voice", .vocals, [.balanced])])
        #expect(limited.availableGoals == [.backing])
    }
}
