import Foundation

/// On-disk layout. Everything lives under one root so tests can relocate it.
///
///     <root>/library.sqlite
///     <root>/Models/                       downloaded model weights
///     <root>/Songs/<uuid>/source.<ext>     managed copy of the imported audio
///     <root>/Songs/<uuid>/artwork.<ext>
///     <root>/Songs/<uuid>/stems/<job>/     separated stems (lossless WAV)
public struct AppPaths: Sendable {
    public let root: URL

    public init(root: URL) { self.root = root }

    /// ~/Library/Application Support/GuitarCompanion
    public static func standard() throws -> AppPaths {
        let base = try FileManager.default.url(for: .applicationSupportDirectory, in: .userDomainMask,
                                               appropriateFor: nil, create: true)
        return AppPaths(root: base.appendingPathComponent("GuitarCompanion", isDirectory: true))
    }

    public var database: URL { root.appendingPathComponent("library.sqlite") }
    public var models: URL { root.appendingPathComponent("Models", isDirectory: true) }
    public var songs: URL { root.appendingPathComponent("Songs", isDirectory: true) }
    public var logs: URL { root.appendingPathComponent("Logs", isDirectory: true) }
    /// `$HOME` for the worker, so third-party caches stay inside the app's folder.
    public var workerHome: URL { root.appendingPathComponent("WorkerHome", isDirectory: true) }

    public func songDirectory(for id: UUID) -> URL {
        songs.appendingPathComponent(id.uuidString, isDirectory: true)
    }

    public func createDirectories() throws {
        for dir in [root, models, songs, logs, workerHome] {
            try FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        }
    }
}
