import Foundation
import Testing
@testable import GuitarCompanionCore

func fixture(_ name: String) -> URL {
    Bundle.module.url(forResource: "Fixtures/\(name)", withExtension: nil)!
}

@Suite struct AudioImporterTests {
    @Test func importsWavIntoManagedSongDirectory() async throws {
        let root = try makeTempDir(); defer { try? FileManager.default.removeItem(at: root) }
        let source = root.appendingPathComponent("My Riff.wav")
        try writeTone(to: source, seconds: 1.5, sampleRate: 48_000)
        let paths = AppPaths(root: root.appendingPathComponent("lib"))
        try paths.createDirectories()

        let song = try await AudioImporter(paths: paths).importFile(at: source)

        #expect(song.title == "My Riff")
        #expect(abs(song.durationSeconds - 1.5) < 0.01)
        #expect(song.sampleRate == 48_000)
        #expect(song.originalPath == source.path)
        #expect(song.sourceFileName == "source.wav")
        let copy = paths.songDirectory(for: song.id).appendingPathComponent("source.wav")
        #expect(FileManager.default.contentsEqual(atPath: copy.path, andPath: source.path))
        #expect(FileManager.default.fileExists(atPath: source.path), "original must remain untouched")
    }

    @Test func readsTagsAndArtworkFromM4A() async throws {
        let root = try makeTempDir(); defer { try? FileManager.default.removeItem(at: root) }
        let paths = AppPaths(root: root); try paths.createDirectories()
        let song = try await AudioImporter(paths: paths).importFile(at: fixture("tagged.m4a"))
        #expect(song.title == "Fixture Title")
        #expect(song.artist == "Fixture Artist")
        #expect(song.album == "Fixture Album")
        let art = try #require(song.artworkFileName)
        #expect(FileManager.default.fileExists(atPath: paths.songDirectory(for: song.id).appendingPathComponent(art).path))
    }

    @Test(arguments: ["plain.mp3", "plain.flac"])
    func importsCompressedFormats(name: String) async throws {
        let root = try makeTempDir(); defer { try? FileManager.default.removeItem(at: root) }
        let paths = AppPaths(root: root); try paths.createDirectories()
        let song = try await AudioImporter(paths: paths).importFile(at: fixture(name))
        #expect(abs(song.durationSeconds - 2) < 0.1)
        #expect(song.sampleRate > 0)
    }

    @Test func rejectsUnsupportedExtension() async throws {
        let root = try makeTempDir(); defer { try? FileManager.default.removeItem(at: root) }
        let file = root.appendingPathComponent("notes.txt")
        try Data("hello".utf8).write(to: file)
        let paths = AppPaths(root: root.appendingPathComponent("lib")); try paths.createDirectories()
        await #expect(throws: ImportError.unsupportedFormat("txt")) {
            try await AudioImporter(paths: paths).importFile(at: file)
        }
    }

    @Test func rejectsCorruptAudioAndLeavesNoDebris() async throws {
        let root = try makeTempDir(); defer { try? FileManager.default.removeItem(at: root) }
        let paths = AppPaths(root: root); try paths.createDirectories()
        await #expect(throws: ImportError.unreadable("corrupt.mp3")) {
            try await AudioImporter(paths: paths).importFile(at: fixture("corrupt.mp3"))
        }
        #expect(try FileManager.default.contentsOfDirectory(atPath: paths.songs.path).isEmpty)
    }

    @Test func rejectsMissingFile() async throws {
        let root = try makeTempDir(); defer { try? FileManager.default.removeItem(at: root) }
        let paths = AppPaths(root: root); try paths.createDirectories()
        await #expect(throws: ImportError.fileNotFound("ghost.wav")) {
            try await AudioImporter(paths: paths).importFile(at: root.appendingPathComponent("ghost.wav"))
        }
    }

    @Test func supportedExtensionsMatchSpecification() {
        #expect(AudioImporter.supportedExtensions == ["mp3", "wav", "flac", "m4a", "aac", "aif", "aiff"])
    }
}
