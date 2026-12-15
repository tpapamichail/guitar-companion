import Foundation
import Testing
@testable import GuitarCompanionCore

@Suite struct LyricsTests {
    @Test func lyricsSurviveReopeningAndOldSongsStillLoad() throws {
        let dir = try makeTempDir()
        defer { try? FileManager.default.removeItem(at: dir) }
        let db = dir.appendingPathComponent("library.sqlite")
        var song = sampleSong()
        let oldData = try JSONEncoder().encode(song)
        #expect(try JSONDecoder().decode(Song.self, from: oldData).lyrics == nil)
        song.lyrics = "[00:02.30] Hello"
        try LibraryStore(databaseURL: db).upsert(song)
        #expect(try LibraryStore(databaseURL: db).allSongs().first?.lyrics == song.lyrics)
    }

    @Test func handlesMetadataRepeatedTagsOffsetAndBackwardSeeks() {
        let lyrics = Lyrics("\u{feff}[ar:Test]\r\n[01:03.125][00:02.5] Ρεφρέν\r\n[00:04.25]Next\n[00:07]\n[offset:+250]")
        #expect(lyrics.lines.map(\.start) == [2.25, 4, 6.75, 62.875])
        #expect(lyrics.lines.map(\.text) == ["Ρεφρέν", "Next", "", "Ρεφρέν"])
        #expect(lyrics.index(at: 2) == nil)
        #expect(lyrics.index(at: 4) == 1)
        #expect(lyrics.index(at: 8) == 2)
        #expect(lyrics.index(at: 63) == 3)
        #expect(lyrics.index(at: 2.25) == 0)
    }

    @Test func keepsTranslationsAndIgnoresEnhancedTags() {
        let lyrics = Lyrics("[00:00.1]<00:00.10>Hello <00:01.00>there\n[00:00.10]Γεια\n[offset:-100]")
        #expect(lyrics.lines.count == 1)
        #expect(lyrics.lines.first?.text == "Hello there\nΓεια")
        #expect(lyrics.lines.first?.start == 0.2)
    }

    @Test func plainTextAndInvalidTagsNeverInventTimings() {
        let lyrics = Lyrics("[Verse]\nFirst\n\n[00:78]Last")
        #expect(!lyrics.isSynced)
        #expect(lyrics.lines.map(\.text) == ["[Verse]", "First", "", "[00:78]Last"])
        #expect(lyrics.index(at: 42) == nil)
        #expect(Lyrics("[ar:Artist]\n[00:02.00]").lines.isEmpty)
    }

    @Test func songbookUsesOverlappingChordsAndKeepsBoundariesWhenTransposed() {
        let lyrics = Lyrics("[00:02]One two three four\n[00:06]Last\n[00:08]")
        let c = Chord(root: 0, isMinor: false)
        let am = Chord(root: 9, isMinor: true)
        let chords = [
            ChordSegment(start: 0, end: 2, chord: am, confidence: 1),
            ChordSegment(start: 2, end: 4, chord: c, confidence: 1),
            ChordSegment(start: 4, end: 7, chord: am, confidence: 0.4),
            ChordSegment(start: 7, end: 8, chord: nil, confidence: 0),
            ChordSegment(start: 8, end: 10, chord: c, confidence: 1)
        ]
        let rows = lyrics.songbook(chords: chords, duration: 10, transpose: 2)
        #expect(rows.map(\.start) == [0, 2, 6, 8])
        #expect(rows[0].words.map(\.chords) == [["Bm"]])
        #expect(rows[1].words.map(\.text) == ["One", "two", "three", "four"])
        #expect(rows[1].words.map(\.chords) == [["D"], [], ["≈Bm"], []])
        #expect(rows[2].words.map(\.chords) == [["≈Bm"]])
        #expect(rows[3].words.map(\.chords) == [["D"]])
        #expect(Lyrics("No timing").songbook(chords: chords, duration: 10, transpose: 0)[0].words.isEmpty)
    }

    @Test func searchEscapesMetadataAndOmitsUnknownArtist() throws {
        let url = try #require(LyricsSearch.request(title: "A+B & Γ?", artist: "  ").url)
        #expect(url.host == "lrclib.net")
        #expect(url.path == "/api/search")
        #expect(url.absoluteString.contains("%2B"))
        #expect(URLComponents(url: url, resolvingAgainstBaseURL: false)?.queryItems ==
                [URLQueryItem(name: "track_name", value: "A+B & Γ?")])
    }

    @Test func ranksSyncedMatchesNearRecordingLengthAndSkipsInstrumentals() throws {
        let response = """
        [
          {"id":1,"trackName":"A","artistName":"B","duration":180,"plainLyrics":"Hello"},
          {"id":2,"trackName":"A","artistName":"B","duration":270,"syncedLyrics":"[00:01]Long"},
          {"id":3,"trackName":"A","artistName":"B","duration":181,"syncedLyrics":"[00:02]Hi","plainLyrics":"Hi"},
          {"id":4,"trackName":"A","artistName":"B","duration":180,"instrumental":true},
          {"id":5,"trackName":"A","artistName":"B","duration":180,"syncedLyrics":" ","plainLyrics":null}
        ]
        """
        let results = try LyricsSearch.matches(Data(response.utf8), duration: 180)
        #expect(results.map(\.id) == [3, 1, 2])
        #expect(results.first?.text == "[00:02]Hi")
        #expect(results[1].text == "Hello")
    }

    @Test func mixedInputDoesNotSilentlyLoseUntimedLines() {
        let lyrics = Lyrics("[ar:Band]\n[00:02]First\nSecond\n[00:04]Third")
        #expect(!lyrics.isSynced)
        #expect(lyrics.lines.map(\.text) == ["First", "Second", "Third"])
    }

    @Test func importsUTF8WithoutChangingSourceAndRejectsOversizeFiles() throws {
        let dir = try makeTempDir()
        defer { try? FileManager.default.removeItem(at: dir) }
        let url = dir.appendingPathComponent("song.lrc")
        let text = "[00:02]Καλημέρα"
        try text.write(to: url, atomically: true, encoding: .utf8)
        #expect(try Lyrics.read(url) == text)
        #expect(try String(contentsOf: url, encoding: .utf8) == text)
        try Data(repeating: 65, count: 1_048_577).write(to: url)
        #expect(throws: (any Error).self) { try Lyrics.read(url) }
    }

    @MainActor
    @Test func followsSampleRoundedSeeksPlaybackSpeedAndLoopWrap() throws {
        let dir = try makeTempDir()
        defer { try? FileManager.default.removeItem(at: dir) }
        let url = dir.appendingPathComponent("tone.wav")
        try writeTone(to: url, seconds: 4)
        let player = try MultitrackPlayer(offlineRendering: true)
        try player.load(stems: [.guitar: url])
        let rows = Lyrics("[00:01.001]First\n[00:01.5]Second\n[00:02]Third").lines
        player.seek(to: 1.001)
        #expect(player.lyricIndex(in: rows) == 0)
        let loop = try #require(LoopRegion(start: 1, end: 2))
        #expect(loop.contains(1))
        #expect(!loop.contains(2))
        player.loop = loop
        player.rate = 0.5
        player.play()
        _ = try player.renderOffline(seconds: 1.2)
        #expect(player.lyricIndex(in: rows) == 1)
        _ = try player.renderOffline(seconds: 1)
        #expect(player.lyricIndex(in: rows) == 0)
    }

    @Test func preservesSectionLabelsInPlainText() {
        let lyrics = Lyrics("[Verse: Solo]\nFirst line\n[Chorus: All]\nSecond line")
        #expect(lyrics.lines.map(\.text) == ["[Verse: Solo]", "First line", "[Chorus: All]", "Second line"])
    }
}
