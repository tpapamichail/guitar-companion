import AppKit
import GuitarCompanionCore
import Observation
import OSLog
import UniformTypeIdentifiers

let log = Logger(subsystem: "app.guitarcompanion", category: "app")

/// UI coordinator. All domain rules live in GuitarCompanionCore; this type
/// wires services together and exposes observable state to SwiftUI.
@Observable
@MainActor
final class AppModel {
    enum WorkerStatus: Equatable {
        case connecting
        case ready(WorkerInfo)
        case unavailable(String)
    }

    struct Job {
        let songID: UUID
        let modelName: String
        let started: Date
        var stage: SeparationStage?
        var fraction: Double?
        var task: Task<Void, Never>?
    }

    // Library
    private(set) var songs: [Song] = []
    var query = LibraryQuery()
    var selectedSongID: UUID?
    var visibleSongs: [Song] { query.apply(to: songs) }
    var selectedSong: Song? { songs.first { $0.id == selectedSongID } }

    // Models & separation
    private(set) var models: [SeparationModel] = []
    private(set) var workerStatus: WorkerStatus = .connecting
    var mode: SeparationMode = .vocals
    var quality: QualityTier = .balanced
    private(set) var job: Job?
    var selection: ModelSelection { ModelSelection(models: models) }

    // Playback
    let player: MultitrackPlayer
    private(set) var loadedSongID: UUID?
    private(set) var isPlaying = false
    private(set) var mixer: MixerState?

    // Feedback
    var alert: AlertContent?
    var isImporting = false
    private(set) var importInProgress = false
    private(set) var exportInProgress = false

    let paths: AppPaths
    private let manager: LibraryManager
    private let importer: AudioImporter
    private let client: WorkerClient?
    private var saveMixerTask: Task<Void, Never>?

    init() {
        do {
            #if DEBUG
            paths = try DebugAutomation.libraryRoot.map(AppPaths.init(root:)) ?? AppPaths.standard()
            #else
            paths = try AppPaths.standard()
            #endif
            try paths.createDirectories()
            let store = try LibraryStore(databaseURL: paths.database)
            manager = LibraryManager(store: store, paths: paths)
            player = try MultitrackPlayer()
        } catch {
            fatalError("Cannot initialise the local library: \(error.localizedDescription)")
        }
        importer = AudioImporter(paths: paths)
        if let launch = WorkerLocator.launch(paths: paths, environment: ProcessInfo.processInfo.environment,
                                              info: Bundle.main.infoDictionary) {
            client = WorkerClient(launch: launch)
        } else {
            client = nil
            workerStatus = .unavailable(String(localized: "The AI worker is not configured. See README → Worker setup.", bundle: .module))
        }
        player.onPlaybackFinished = { [weak self] in self?.isPlaying = false }
        reloadSongs()
        Task { await connectWorker() }
        #if DEBUG
        DebugAutomation.runIfRequested(self)
        #endif
    }

    // MARK: - Library

    func reloadSongs() {
        do { songs = try manager.store.allSongs() } catch { show(error) }
    }

    func importFiles(_ urls: [URL]) async {
        importInProgress = true
        defer { importInProgress = false }
        var lastImported: Song?
        var failures: [String] = []
        for url in urls {
            let scoped = url.startAccessingSecurityScopedResource()
            defer { if scoped { url.stopAccessingSecurityScopedResource() } }
            do {
                let song = try await importer.importFile(at: url)
                try manager.store.upsert(song)
                lastImported = song
            } catch {
                failures.append("\(url.lastPathComponent): \(error.localizedDescription)")
            }
        }
        reloadSongs()
        if let lastImported { selectedSongID = lastImported.id }
        if !failures.isEmpty {
            alert = AlertContent(title: String(localized: "Some files could not be imported", bundle: .module),
                                 message: failures.joined(separator: "\n"))
        }
    }

    func toggleFavorite(_ song: Song) {
        var updated = song
        updated.isFavorite.toggle()
        save(updated)
    }

    func delete(_ song: Song) {
        if loadedSongID == song.id { unloadPlayer() }
        do { try manager.delete(song) } catch { show(error) }
        if selectedSongID == song.id { selectedSongID = nil }
        reloadSongs()
    }

    func deleteStems(of song: Song) {
        if loadedSongID == song.id { unloadPlayer() }
        do { save(try manager.deleteStems(of: song)) } catch { show(error) }
    }

    func artworkURL(for song: Song) -> URL? { manager.artworkURL(for: song) }

    private func save(_ song: Song) {
        do {
            try manager.store.upsert(song)
            if let index = songs.firstIndex(where: { $0.id == song.id }) { songs[index] = song }
        } catch { show(error) }
    }

    // MARK: - Worker & separation

    func connectWorker() async {
        guard let client else { return }
        workerStatus = .connecting
        do {
            let info = try await client.hello()
            models = try await client.listModels()
            if let first = selection.availableModes.first { mode = first }
            if let tier = selection.availableTiers(for: mode).first { quality = tier }
            workerStatus = .ready(info)
            log.info("Worker ready on \(info.device, privacy: .public)")
        } catch {
            workerStatus = .unavailable(error.localizedDescription)
            log.error("Worker unavailable: \(error.localizedDescription, privacy: .public)")
        }
    }

    func startSeparation(for song: Song) {
        guard job == nil, let client, let model = selection.model(for: mode, tier: quality) else { return }
        if loadedSongID == song.id { unloadPlayer() }
        let service = SeparationService(client: client, store: manager.store, paths: paths)
        let quality = self.quality
        job = Job(songID: song.id, modelName: model.displayName, started: Date())
        job?.task = Task {
            do {
                let updated = try await service.separate(song: song, model: model, quality: quality) { update in
                    Task { @MainActor in self.apply(update) }
                }
                job = nil
                save(updated)
                models = (try? await client.listModels()) ?? models
                if selectedSongID == updated.id { loadPlayer(for: updated) }
            } catch WorkerClientError.cancelled {
                job = nil
            } catch {
                job = nil
                alert = AlertContent(title: String(localized: "Separation failed", bundle: .module),
                                     message: error.localizedDescription, offerLog: true)
            }
        }
    }

    func cancelSeparation() {
        job?.task?.cancel()
    }

    private func apply(_ update: SeparationUpdate) {
        guard job != nil else { return }
        switch update {
        case .stage(let stage):
            job?.stage = stage
            job?.fraction = nil
        case .progress(let fraction, let stage):
            job?.stage = stage
            job?.fraction = fraction
        case .finished: job?.stage = .finalizing
        }
    }

    // MARK: - Playback

    func loadPlayer(for song: Song) {
        guard song.hasStems else { return }
        if loadedSongID == song.id { return }
        do {
            try player.load(stems: manager.stemURLs(for: song))
            let state = song.mixer ?? MixerState(stems: Array(song.stems.keys))
            mixer = state
            player.apply(state)
            loadedSongID = song.id
            isPlaying = false
        } catch {
            unloadPlayer()
            show(error)
        }
    }

    func unloadPlayer() {
        player.unload()
        loadedSongID = nil
        mixer = nil
        isPlaying = false
    }

    func togglePlayback() {
        guard loadedSongID != nil else { return }
        if player.isPlaying {
            player.pause()
        } else {
            player.play()
            markPracticed()
        }
        isPlaying = player.isPlaying
    }

    func stopPlayback() {
        player.stop()
        isPlaying = false
    }

    func seek(to time: TimeInterval) { player.seek(to: time) }

    func updateMixer(_ transform: (inout MixerState) -> Void) {
        guard var state = mixer, let id = loadedSongID else { return }
        transform(&state)
        mixer = state
        player.apply(state)
        saveMixerTask?.cancel()
        saveMixerTask = Task { [weak self] in
            try? await Task.sleep(for: .milliseconds(400))
            guard !Task.isCancelled, let self, var song = self.songs.first(where: { $0.id == id }) else { return }
            song.mixer = state
            self.save(song)
        }
    }

    private func markPracticed() {
        guard let id = loadedSongID, var song = songs.first(where: { $0.id == id }) else { return }
        song.lastPracticed = Date()
        save(song)
    }

    // MARK: - Export

    enum ExportPreset { case currentMix, vocalsOnly, withoutVocals }

    func export(_ song: Song, preset: ExportPreset, format: ExportFormat) {
        guard let base = (loadedSongID == song.id ? mixer : song.mixer) ?? (song.hasStems ? MixerState(stems: Array(song.stems.keys)) : nil)
        else { return }
        var state = base
        switch preset {
        case .currentMix: break
        case .vocalsOnly:
            for kind in state.stems { state[kind].isSoloed = false; state[kind].isMuted = kind != .vocals }
        case .withoutVocals:
            for kind in state.stems { state[kind].isSoloed = false; state[kind].isMuted = kind == .vocals }
        }
        let panel = NSSavePanel()
        panel.allowedContentTypes = [format == .wav ? .wav : UTType(filenameExtension: "flac") ?? .audio]
        let suffix = switch preset {
        case .currentMix: "Mix"
        case .vocalsOnly: "Vocals"
        case .withoutVocals: "Backing"
        }
        panel.nameFieldStringValue = "\(song.title) - \(suffix).\(format.fileExtension)"
        panel.canCreateDirectories = true
        guard panel.runModal() == .OK, let destination = panel.url else { return }

        let stems = manager.stemURLs(for: song)
        let mix = state
        exportInProgress = true
        Task {
            let result = await Task.detached(priority: .userInitiated) { () -> Result<ExportReport, Error> in
                Result { try MixdownExporter.export(stems: stems, mixer: mix, to: destination, format: format) }
            }.value
            exportInProgress = false
            switch result {
            case .success(let report):
                if report.normalizationGain < 1 {
                    let db = 20 * log10(report.normalizationGain)
                    alert = AlertContent(title: String(localized: "Export complete", bundle: .module),
                                         message: String(format: String(localized: "The mix would have clipped, so it was lowered by %.1f dB.", bundle: .module), -db))
                }
                NSWorkspace.shared.activateFileViewerSelecting([destination])
            case .failure(let error):
                show(error)
            }
        }
    }

    // MARK: - Helpers

    func revealWorkerLog() {
        NSWorkspace.shared.activateFileViewerSelecting([paths.logs.appendingPathComponent("worker.log")])
    }

    private func show(_ error: Error) {
        log.error("\(error.localizedDescription, privacy: .public)")
        alert = AlertContent(title: String(localized: "Something went wrong", bundle: .module),
                             message: error.localizedDescription)
    }
}

struct AlertContent: Identifiable {
    let id = UUID()
    var title: String
    var message: String
    var offerLog = false
}
