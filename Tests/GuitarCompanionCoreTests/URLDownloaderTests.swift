import Foundation
import Testing
@testable import GuitarCompanionCore

@Suite struct URLDownloaderTests {
    @Test(arguments: ["https://example.com/watch?v=1", "http://example.org/a/b.mp3", "  https://example.com/x  "])
    func acceptsWebAddresses(text: String) throws {
        let url = try URLDownloader.validate(text)
        #expect(url.scheme == "https" || url.scheme == "http")
    }

    @Test(arguments: ["", "ftp://example.com/a", "file:///etc/passwd", "-o /tmp/x", "--exec rm", "https://",
                      "javascript:alert(1)", "example.com/no-scheme", "https://exa mple.com/"])
    func rejectsAnythingElse(text: String) {
        #expect(throws: URLDownloadError.invalidAddress) { try URLDownloader.validate(text) }
    }

    @Test func argumentsIgnoreUserConfigAndEndWithTheAddress() throws {
        let url = try URLDownloader.validate("https://example.com/v")
        let args = URLDownloader.arguments(for: url, outputTemplate: "/w/download.%(ext)s")
        #expect(args.contains("--ignore-config"))
        #expect(args.contains("--no-playlist"))
        #expect(Array(args.suffix(2)) == ["--", "https://example.com/v"])
        // No credentials or browser cookies: only freely accessible media.
        #expect(!args.contains { $0.contains("cookies") || $0 == "--username" || $0 == "--password" })
        #expect(!args.contains { $0.hasPrefix("--exec") })
    }

    @Test func printsMetadataBeforeTheFilePath() throws {
        let args = URLDownloader.arguments(for: try URLDownloader.validate("https://example.com/v"), outputTemplate: "/w/d.%(ext)s")
        let prints = args.indices.filter { args[$0] == "--print" }.map { args[$0 + 1] }
        #expect(prints == ["after_move:%(.{title,uploader,artist,track})j", "after_move:filepath"])
    }

    @Test func extractsAudioToAFormatTheImporterAccepts() throws {
        // Sites often serve their best audio as Opus in WebM, which the importer rejects.
        let url = try URLDownloader.validate("https://example.com/v")
        let args = URLDownloader.arguments(for: url, outputTemplate: "/w/download.%(ext)s")
        let format = try #require(args.firstIndex(of: "--audio-format")).advanced(by: 1)
        #expect(args.contains("--extract-audio"))
        #expect(args[format] == "wav")
        #expect(AudioImporter.supportedExtensions.contains(args[format]))
    }

    @Test func asksForTheThumbnailAsJPEG() throws {
        let args = URLDownloader.arguments(for: try URLDownloader.validate("https://example.com/v"), outputTemplate: "/w/d.%(ext)s")
        #expect(args.contains("--write-thumbnail"))
        let convert = try #require(args.firstIndex(of: "--convert-thumbnails")).advanced(by: 1)
        #expect(args[convert] == "jpg")
    }

    @Test func returnsTheThumbnailWrittenNextToTheAudio() async throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let work = dir.appendingPathComponent("work")
        let tool = try stub(dir, thumbnail: true)
        let result = try await URLDownloader(tool: tool, workDirectory: work)
            .download(try URLDownloader.validate("https://example.com/song"))
        let thumbnail = try #require(result.thumbnail)
        #expect(thumbnail.lastPathComponent == "download.jpg")
        #expect(try Data(contentsOf: thumbnail) == Data("JPEG".utf8))
    }

    @Test func aMissingThumbnailIsNotAnError() async throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let result = try await URLDownloader(tool: try stub(dir), workDirectory: dir.appendingPathComponent("work"))
            .download(try URLDownloader.validate("https://example.com/song"))
        #expect(result.thumbnail == nil)
    }

    /// An executable standing in for yt-dlp: logs its arguments, copies a WAV
    /// to the `-o` location and prints the final path (or runs `body`).
    func stub(_ dir: URL, body: String? = nil, thumbnail: Bool = false) throws -> URL {
        let source = dir.appendingPathComponent("fixture.wav")
        try writeTone(to: source, seconds: 1)
        let script = dir.appendingPathComponent("yt-dlp")
        let defaultBody = """
            out=""; prev=""
            for a in "$@"; do [ "$prev" = "-o" ] && out="$a"; prev="$a"; done
            file="${out%.%(ext)s}.wav"
            cp '\(source.path)' "$file"
            \(thumbnail ? "printf JPEG > \"${out%.%(ext)s}.jpg\"" : "")
            echo "[download] progress line"
            echo '{"title": "Artist X - Song Y (Official Video)", "uploader": "Artist X", "artist": null, "track": null}'
            echo "$file"
            """
        let text = "#!/bin/sh\nprintf '%s\\n' \"$@\" > '\(dir.path)/args.txt'\n" + (body ?? defaultBody) + "\n"
        try Data(text.utf8).write(to: script)
        try FileManager.default.setAttributes([.posixPermissions: 0o755], ofItemAtPath: script.path)
        return script
    }

    @Test func downloadsIntoTheWorkFolder() async throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let work = dir.appendingPathComponent("work")
        let downloader = URLDownloader(tool: try stub(dir), workDirectory: work)
        let result = try await downloader.download(try URLDownloader.validate("https://example.com/song"))
        let file = result.file
        #expect(result.metadata?.suggestedTitle == "Song Y")
        #expect(result.metadata?.suggestedArtist == "Artist X")
        #expect(file.deletingLastPathComponent().standardizedFileURL == work.standardizedFileURL)
        #expect(FileManager.default.fileExists(atPath: file.path))
        let args = try String(contentsOf: dir.appendingPathComponent("args.txt"), encoding: .utf8)
            .split(separator: "\n").map(String.init)
        #expect(Array(args.suffix(2)) == ["--", "https://example.com/song"])
    }

    @Test func rejectsAReportedPathOutsideTheWorkFolder() async throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let tool = try stub(dir, body: "echo /etc/hosts")
        let downloader = URLDownloader(tool: tool, workDirectory: dir.appendingPathComponent("work"))
        await #expect(throws: URLDownloadError.unexpectedOutput) {
            try await downloader.download(try URLDownloader.validate("https://example.com/song"))
        }
    }

    @Test func reportsTheToolsError() async throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let tool = try stub(dir, body: "echo 'ERROR: This video is DRM protected' >&2; exit 1")
        let downloader = URLDownloader(tool: tool, workDirectory: dir.appendingPathComponent("work"))
        do {
            _ = try await downloader.download(try URLDownloader.validate("https://example.com/song"))
            Issue.record("expected a failure")
        } catch let URLDownloadError.failed(message) {
            #expect(message.contains("DRM protected"))
        }
    }

    @Test func findsTheToolOnlyInStandardLocations() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let tool = try stub(dir)
        #expect(ToolLocator.ytDlp(searching: [dir]) == tool)
        #expect(ToolLocator.ytDlp(searching: [dir.appendingPathComponent("none")]) == nil)
    }
}
