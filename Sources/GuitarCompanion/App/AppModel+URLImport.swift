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
                let download = try await URLDownloader(tool: tool, workDirectory: work).download(address)
                var song = try await importer.importFile(at: download.file)
                song.originalPath = address.absoluteString
                // The file is named "download"; use what the page says (editable later).
                if song.title == "download" {
                    song.title = download.metadata?.suggestedTitle ?? address.host() ?? song.title
                }
                if song.artist.isEmpty, let artist = download.metadata?.suggestedArtist { song.artist = artist }
                try manager.store.upsert(song)
                // Cover art is optional: a missing or unreadable thumbnail never fails the import.
                if song.artworkFileName == nil, let thumbnail = download.thumbnail,
                   let data = try? Data(contentsOf: thumbnail), let jpeg = try? Artwork.squareCrop(data),
                   let withArtwork = try? manager.setArtwork(jpeg, for: song) {
                    song = withArtwork
                }
                reloadSongs()
                query.clearFilters()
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
