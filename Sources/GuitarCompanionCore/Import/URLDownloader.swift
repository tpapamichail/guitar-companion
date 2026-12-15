import Foundation

public enum URLDownloadError: Error, LocalizedError, Equatable {
    case invalidAddress
    case toolMissing
    case failed(String)
    case unexpectedOutput

    public var errorDescription: String? {
        switch self {
        case .invalidAddress: "Enter a web address starting with https:// or http://."
        case .toolMissing: "yt-dlp and FFmpeg are needed. Install them with Homebrew: brew install yt-dlp ffmpeg"
        case .failed(let message): "The download failed: \(message)"
        case .unexpectedOutput: "The downloader reported an unexpected file."
        }
    }
}

/// Optional import from a web address through a separately installed yt-dlp.
///
/// Only for media the user is entitled to download. The tool runs with an
/// argument array (never a shell), ignores user configuration, receives no
/// cookies or credentials, and so cannot reach anything behind a login,
/// paywall or DRM.
public struct URLDownloader: Sendable {
    public let tool: URL
    public let workDirectory: URL

    public init(tool: URL, workDirectory: URL) {
        self.tool = tool
        self.workDirectory = workDirectory
    }

    /// Accepts only absolute http(s) addresses with a host.
    public static func validate(_ text: String) throws -> URL {
        let trimmed = text.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty, !trimmed.contains(where: \.isWhitespace),
              let components = URLComponents(string: trimmed),
              let scheme = components.scheme?.lowercased(), scheme == "https" || scheme == "http",
              let host = components.host, !host.isEmpty,
              let url = components.url else { throw URLDownloadError.invalidAddress }
        return url
    }

    public static func arguments(for url: URL, outputTemplate: String) -> [String] {
        [
            "--ignore-config", "--no-playlist", "--no-cache-dir", "--no-progress", "--no-mtime",
            "--restrict-filenames", "--no-part",
            "-f", "bestaudio/best",
            // Decode to WAV (needs ffmpeg): the best stream is often Opus/WebM, which
            // the importer does not read; WAV avoids a second lossy encode.
            "--extract-audio", "--audio-format", "wav",
            // Cover art: the page's thumbnail, converted from WebP by ffmpeg.
            "--write-thumbnail", "--convert-thumbnails", "jpg",
            "-o", outputTemplate,
            "--print", "after_move:%(.{title,uploader,artist,track})j",
            "--print", "after_move:filepath",
            "--", url.absoluteString,
        ]
    }

    public struct Download: Sendable {
        public var file: URL
        public var metadata: WebMetadata?
        /// The page's thumbnail (JPEG), when the site has one.
        public var thumbnail: URL?
    }

    /// Downloads into `workDirectory` and returns the file and what the page says about it.
    public func download(_ url: URL) async throws -> Download {
        guard FileManager.default.isExecutableFile(atPath: tool.path) else { throw URLDownloadError.toolMissing }
        try FileManager.default.createDirectory(at: workDirectory, withIntermediateDirectories: true)
        let process = Process()
        process.executableURL = tool
        process.arguments = Self.arguments(for: url, outputTemplate: workDirectory.appendingPathComponent("download.%(ext)s").path)
        process.environment = [
            "PATH": "/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin",  // ffmpeg for remuxing
            "HOME": workDirectory.path,
            "LANG": "en_US.UTF-8",
        ]
        process.currentDirectoryURL = workDirectory
        let stdout = Pipe(), stderr = Pipe()
        process.standardOutput = stdout
        process.standardError = stderr
        process.standardInput = FileHandle.nullDevice

        let (status, output, errors) = try await withTaskCancellationHandler {
            try await withCheckedThrowingContinuation { (continuation: CheckedContinuation<(Int32, Data, Data), Error>) in
                let collected = Collected()
                stdout.fileHandleForReading.readabilityHandler = { collected.appendOut($0.availableData) }
                stderr.fileHandleForReading.readabilityHandler = { collected.appendErr($0.availableData) }
                process.terminationHandler = { p in
                    stdout.fileHandleForReading.readabilityHandler = nil
                    stderr.fileHandleForReading.readabilityHandler = nil
                    collected.appendOut(stdout.fileHandleForReading.readDataToEndOfFile())
                    collected.appendErr(stderr.fileHandleForReading.readDataToEndOfFile())
                    let (out, err) = collected.value
                    continuation.resume(returning: (p.terminationStatus, out, err))
                }
                do { try process.run() } catch { continuation.resume(throwing: error) }
            }
        } onCancel: {
            process.terminate()
        }
        try Task.checkCancellation()
        guard status == 0 else {
            let text = String(decoding: errors, as: UTF8.self)
            let lines = text.split(separator: "\n").map(String.init)
            let message = lines.last { $0.hasPrefix("ERROR") } ?? lines.last ?? "exit status \(status)"
            throw URLDownloadError.failed(message)
        }
        let lines = String(decoding: output, as: UTF8.self).split(separator: "\n").map(String.init)
        guard let last = lines.last else { throw URLDownloadError.unexpectedOutput }
        let metadata = lines.dropLast().reversed().lazy.compactMap(WebMetadata.init(jsonLine:)).first
        let file = URL(fileURLWithPath: last).standardizedFileURL.resolvingSymlinksInPath()
        let folder = workDirectory.standardizedFileURL.resolvingSymlinksInPath()
        guard file.path.hasPrefix(folder.path + "/"), FileManager.default.fileExists(atPath: file.path) else {
            throw URLDownloadError.unexpectedOutput
        }
        let thumbnail = file.deletingPathExtension().appendingPathExtension("jpg")
        let hasThumbnail = FileManager.default.fileExists(atPath: thumbnail.path)
        return Download(file: file, metadata: metadata, thumbnail: hasThumbnail ? thumbnail : nil)
    }
}

private final class Collected: @unchecked Sendable {
    private let lock = NSLock()
    private var out = Data(), err = Data()
    func appendOut(_ d: Data) { lock.withLock { out.append(d) } }
    func appendErr(_ d: Data) { lock.withLock { err.append(d) } }
    var value: (Data, Data) { lock.withLock { (out, err) } }
}
