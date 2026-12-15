import Foundation
import Testing
@testable import GuitarCompanionCore

@Suite struct SongInfoTests {
    @Test func editsTrimmedTitleArtistAndAlbum() throws {
        let song = try sampleSong().withInfo(title: "  Wish You Were Here ", artist: " Pink Floyd", album: "")
        #expect(song.title == "Wish You Were Here")
        #expect(song.artist == "Pink Floyd")
        #expect(song.album == "")
    }

    @Test func titleCannotBeEmpty() {
        #expect(throws: SongInfoError.emptyTitle) { try sampleSong().withInfo(title: "   ", artist: "A", album: "") }
    }
}

@Suite struct WebMetadataTests {
    @Test func prefersMusicFields() {
        let m = WebMetadata(title: "Some Upload Title", uploader: "Label VEVO", artist: "Nirvana", track: "Lithium")
        #expect(m.suggestedTitle == "Lithium")
        #expect(m.suggestedArtist == "Nirvana")
    }

    @Test(arguments: [
        ("Radiohead - Creep (Official Music Video)", "Radiohead", "Creep"),
        ("Daft Punk – Get Lucky [Official Audio] (HD)", "Daft Punk", "Get Lucky"),
        ("Hotel California (Lyrics)", "Eagles - Topic", "Hotel California"),
        ("Live at Wembley", "SomeChannel", "Live at Wembley"),
    ])
    func derivesFromTheVideoTitle(title: String, uploader: String, expectedTitle: String) {
        let m = WebMetadata(title: title, uploader: uploader, artist: nil, track: nil)
        #expect(m.suggestedTitle == expectedTitle)
    }

    @Test func artistFromTitleOrUploader() {
        #expect(WebMetadata(title: "Radiohead - Creep (Official Video)", uploader: "Radiohead", artist: nil, track: nil)
            .suggestedArtist == "Radiohead")
        #expect(WebMetadata(title: "Hotel California", uploader: "Eagles - Topic", artist: nil, track: nil)
            .suggestedArtist == "Eagles")
        #expect(WebMetadata(title: "Hotel California", uploader: nil, artist: nil, track: nil).suggestedArtist == nil)
    }

    @Test func parsesTheToolsJSONLine() throws {
        let line = #"{"title": "A - B (Official Video)", "uploader": "U", "artist": null, "track": null}"#
        let m = try #require(WebMetadata(jsonLine: line))
        #expect(m.title == "A - B (Official Video)")
        #expect(m.uploader == "U")
        #expect(m.artist == nil)
        #expect(WebMetadata(jsonLine: "/not/json") == nil)
    }
}
