import Foundation

/// Finds optional command-line tools in well-known install locations only
/// (never through a shell or the user's PATH).
public enum ToolLocator {
    public static let standardDirectories = ["/opt/homebrew/bin", "/usr/local/bin", "/usr/bin"].map {
        URL(fileURLWithPath: $0, isDirectory: true)
    }

    public static func ffmpeg(searching directories: [URL] = standardDirectories) -> URL? {
        tool("ffmpeg", in: directories)
    }

    /// yt-dlp for the optional URL import (installed separately, e.g. `brew install yt-dlp`).
    public static func ytDlp(searching directories: [URL] = standardDirectories) -> URL? {
        tool("yt-dlp", in: directories)
    }

    public static func tool(_ name: String, in directories: [URL]) -> URL? {
        directories.map { $0.appendingPathComponent(name) }
            .first { FileManager.default.isExecutableFile(atPath: $0.path) }
    }
}
