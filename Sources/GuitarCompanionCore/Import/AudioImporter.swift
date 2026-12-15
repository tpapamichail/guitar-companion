@preconcurrency import AVFoundation
import Foundation

public enum ImportError: Error, Equatable, LocalizedError {
    case unsupportedFormat(String)
    case fileNotFound(String)
    case unreadable(String)

    public var errorDescription: String? {
        switch self {
        case .unsupportedFormat(let ext): "Unsupported audio format: .\(ext)"
        case .fileNotFound(let name): "File not found: \(name)"
        case .unreadable(let name): "The file \(name) could not be decoded as audio."
        }
    }
}

/// Validates a local audio file, reads its metadata and copies it into the
/// library. The user's original file is only read, never moved or modified.
public struct AudioImporter: Sendable {
    public static let supportedExtensions = ["mp3", "wav", "flac", "m4a", "aac", "aif", "aiff"]

    private let paths: AppPaths

    public init(paths: AppPaths) { self.paths = paths }

    public func importFile(at url: URL, date: Date = Date()) async throws -> Song {
        let url = url.standardizedFileURL.resolvingSymlinksInPath()
        let ext = url.pathExtension.lowercased()
        guard Self.supportedExtensions.contains(ext) else { throw ImportError.unsupportedFormat(ext) }
        var isDirectory: ObjCBool = false
        guard FileManager.default.fileExists(atPath: url.path, isDirectory: &isDirectory), !isDirectory.boolValue else {
            throw ImportError.fileNotFound(url.lastPathComponent)
        }

        guard AudioSniffer.container(ofFileAt: url) != nil else {
            throw ImportError.unreadable(url.lastPathComponent)
        }
        // Decoding through AVAudioFile proves the file is real audio before anything is copied.
        let audioFile: AVAudioFile
        do { audioFile = try AVAudioFile(forReading: url) } catch {
            throw ImportError.unreadable(url.lastPathComponent)
        }
        let sampleRate = audioFile.fileFormat.sampleRate
        guard audioFile.length > 0, sampleRate > 0 else { throw ImportError.unreadable(url.lastPathComponent) }
        let duration = Double(audioFile.length) / sampleRate

        let metadata = await Self.readMetadata(url)
        let id = UUID()
        let directory = paths.songDirectory(for: id)
        do {
            try FileManager.default.createDirectory(at: directory, withIntermediateDirectories: true)
            let sourceName = "source.\(ext)"
            try FileManager.default.copyItem(at: url, to: directory.appendingPathComponent(sourceName))
            var artworkName: String?
            if let artwork = metadata.artwork {
                let name = "artwork.\(Self.imageExtension(for: artwork))"
                try artwork.write(to: directory.appendingPathComponent(name))
                artworkName = name
            }
            return Song(id: id,
                        title: metadata.title ?? url.deletingPathExtension().lastPathComponent,
                        artist: metadata.artist ?? "",
                        album: metadata.album ?? "",
                        durationSeconds: duration, sampleRate: sampleRate,
                        sourceFileName: sourceName, originalPath: url.path,
                        artworkFileName: artworkName, dateImported: date)
        } catch {
            try? FileManager.default.removeItem(at: directory)
            throw error
        }
    }

    struct Metadata { var title, artist, album: String?; var artwork: Data? }

    static func readMetadata(_ url: URL) async -> Metadata {
        let asset = AVURLAsset(url: url)
        var result = Metadata()
        guard let items = try? await asset.load(.commonMetadata) else { return result }
        for item in items {
            switch item.commonKey {
            case .commonKeyTitle: result.title = try? await item.load(.stringValue)
            case .commonKeyArtist: result.artist = try? await item.load(.stringValue)
            case .commonKeyAlbumName: result.album = try? await item.load(.stringValue)
            case .commonKeyArtwork: result.artwork = try? await item.load(.dataValue)
            default: break
            }
        }
        result.title = result.title?.trimmedNonEmpty
        result.artist = result.artist?.trimmedNonEmpty
        result.album = result.album?.trimmedNonEmpty
        return result
    }

    static func imageExtension(for data: Data) -> String {
        data.starts(with: [0x89, 0x50, 0x4E, 0x47]) ? "png" : "jpg"
    }
}

extension String {
    var trimmedNonEmpty: String? {
        let trimmed = trimmingCharacters(in: .whitespacesAndNewlines)
        return trimmed.isEmpty ? nil : trimmed
    }
}
