import Foundation
import Testing
@testable import GuitarCompanionCore

@Suite struct PracticeDataTests {
    @Test func loopsAndPracticeSettingsPersistWithTheSong() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let db = dir.appendingPathComponent("l.sqlite")
        var song = sampleSong()
        song.loops = [SavedLoop(name: "Chorus riff", region: LoopRegion(start: 30, end: 42.5)!)]
        song.practice = PracticeSettings(rate: 0.75, pitchSemitones: -2)
        try LibraryStore(databaseURL: db).upsert(song)
        let loaded = try #require(try LibraryStore(databaseURL: db).allSongs().first)
        #expect(loaded.loops == song.loops)
        #expect(loaded.practice == PracticeSettings(rate: 0.75, pitchSemitones: -2))
    }

    @Test func songsSavedBeforePhaseTwoStillDecode() throws {
        // A Phase 1 document has no loops/practice keys.
        let legacy = #"{"id":"6F1C2D3E-0000-4000-8000-000000000001","title":"Old","artist":"","album":"","durationSeconds":3,"sampleRate":44100,"sourceFileName":"source.wav","originalPath":"/x.wav","stems":{},"isFavorite":false,"dateImported":0}"#
        let song = try JSONDecoder().decode(Song.self, from: Data(legacy.utf8))
        #expect(song.loops.isEmpty)
        #expect(song.practice == PracticeSettings())
    }

    @Test func newLoopNamesAreNumberedSequentially() {
        var song = sampleSong()
        #expect(song.nextLoopName(prefix: "Loop") == "Loop 1")
        song.loops = [SavedLoop(name: "Loop 1", region: LoopRegion(start: 0, end: 1)!),
                      SavedLoop(name: "Solo", region: LoopRegion(start: 2, end: 3)!)]
        #expect(song.nextLoopName(prefix: "Loop") == "Loop 2")
    }
}

@Suite struct WaveformTests {
    @Test func peaksFollowTheSignalEnvelope() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let url = dir.appendingPathComponent("w.wav")
        // first second silent, second second a 0.5 amplitude tone
        try writeTone(to: url, seconds: 2) { i, sr in i < Int(sr) ? 0 : 0.5 * sin(2 * .pi * 220 * Float(i) / Float(sr)) }
        let peaks = try Waveform.peaks(of: url, bins: 100)
        #expect(peaks.count == 100)
        #expect(peaks[..<48].allSatisfy { $0 < 0.001 })
        #expect(peaks[52...].allSatisfy { abs($0 - 0.5) < 0.02 })
    }

    @Test func combinedPeaksOfStemsAreBoundedByOne() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let a = dir.appendingPathComponent("a.wav"), b = dir.appendingPathComponent("b.wav")
        try writeTone(to: a, seconds: 1) { _, _ in 0.8 }
        try writeTone(to: b, seconds: 1) { _, _ in 0.7 }
        let peaks = try Waveform.peaks(of: [a, b], bins: 10)
        #expect(peaks.allSatisfy { $0 <= 1 && $0 > 0.99 })
    }

    @Test func rejectsZeroBins() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let url = dir.appendingPathComponent("w.wav")
        try writeTone(to: url, seconds: 0.5)
        #expect(try Waveform.peaks(of: url, bins: 0).isEmpty)
    }

    @Test func metronomeSettingsDefaultOffForOlderDocuments() throws {
        let old = #"{"rate":0.75,"pitchSemitones":-2}"#
        let settings = try JSONDecoder().decode(PracticeSettings.self, from: Data(old.utf8))
        #expect(settings.rate == 0.75 && settings.pitchSemitones == -2)
        #expect(settings.metronome == false && settings.countInBars == 0 && settings.clickVolume == 0.8)
    }

    @Test func stemsFolderIsTheDirectoryOfTheStems() {
        var song = sampleSong()
        #expect(song.stemsFolder == nil)
        song.stems = [.vocals: "stems/abc/vocals.wav", .instrumental: "stems/abc/instrumental.wav"]
        #expect(song.stemsFolder == "stems/abc")
    }
}
