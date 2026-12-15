import Foundation
import GuitarCompanionCore

extension AppModel {
    var urlImportInProgress: Bool { urlImportTask != nil }

    /// Downloads with yt-dlp into a temporary folder, imports the file into the
    /// library like a local file, then removes the download.
    func importFromWeb(_ text: String) {
        guard urlImportTask == nil else { return }
        let address: URL
        do { address = try URLDownloader.validate(text) } catch { show(error); return }
        guard let tool = ytDlp else { show(URLDownloadError.toolMissing); return }
        let work = FileManager.default.temporaryDirectory.appendingPathComponent("gc-download-\(UUID().uuidString)")
        urlImportTask = Task {
            defer {
                try? FileManager.default.removeItem(at: work)
                urlImportTask = nil
            }
            do {
                let file = try await URLDownloader(tool: tool, workDirectory: work).download(address)
                var song = try await importer.importFile(at: file)
                song.originalPath = address.absoluteString
                if song.title == "download" { song.title = address.host() ?? song.title }
                try manager.store.upsert(song)
                reloadSongs()
                selectedSongID = song.id
            } catch is CancellationError {
            } catch {
                isURLImportPresented = false  // an alert cannot appear over the sheet
                show(error)
            }
        }
    }

    func cancelWebImport() {
        urlImportTask?.cancel()
    }
}
