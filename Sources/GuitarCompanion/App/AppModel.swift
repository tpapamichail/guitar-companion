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

    // Set the application appearance once for all windows, including native panels.
    let appearance = AppearanceSettings { mode in
        NSApplication.shared.appearance = switch mode {
        case .system: nil
        case .light: NSAppearance(named: .aqua)
        case .dark: NSAppearance(named: .darkAqua)
        }
    }

    // Library
    private(set) var songs: [Song] = []
    var query = LibraryQuery()
    var selectedSongID: UUID?
    /// Sidebar selection mapped onto the library query.
    var sidebarSelection: SidebarItem? {
        get {
            if showStatistics { return .statistics }
            return query.artist.map(SidebarItem.artist) ?? .section(query.section)
        }
        set {
            switch newValue {
            case .section(let section): query.section = section; query.artist = nil; showStatistics = false
            case .artist(let name): query.section = .all; query.artist = name; showStatistics = false
            case .statistics: showStatistics = true; studio.refreshStats()
            case nil: break
            }
        }
    }
    var showStatistics = false
    var focusMode = false
    enum PracticeDisplay { case diagrams, lyrics, songbook }
    var practiceDisplay = PracticeDisplay.diagrams
    var editingLyrics = false
    /// Guitar input, tuner, takes and statistics.
    let studio = StudioModel()
    var showGuitarPanel = false
    var visibleSongs: [Song] { query.apply(to: songs) }
    var selectedSong: Song? { songs.first { $0.id == selectedSongID } }

    // Models & separation
    private(set) var models: [SeparationModel] = []
    private(set) var workerStatus: WorkerStatus = .connecting
    private(set) var practiceGoal: PracticeGoal?

    func chooseGoal(_ goal: PracticeGoal) {
        guard selection.availableGoals.contains(goal) else { return }
        mode = goal.mode
        quality = selection.defaultTier(for: mode) ?? quality
        practiceGoal = goal
    }

    var mode: SeparationMode = .vocals {
        didSet {
            if practiceGoal?.mode != mode { practiceGoal = nil }
            quality = selection.tier(for: mode, preferring: quality) ?? quality
        }
    }
    var quality: QualityTier = .max
    private(set) var job: Job?
    var selection: ModelSelection { ModelSelection(models: models) }

    // Playback
    let player: MultitrackPlayer
    private(set) var loadedSongID: UUID?
    private(set) var isPlaying = false
    private(set) var mixer: MixerState?
    private(set) var waveform: [Float] = []
    private(set) var loop: LoopRegion?
    var practice = PracticeSettings()
    // Analysis (tempo, key, chords) of the loaded song.
    var analysis: SongAnalysis?
    var analysisInProgress = false
    var analysisTask: Task<Void, Never>?
    var clickTask: Task<Void, Never>?
    var tapTempo = TapTempo()

    // Feedback
    var alert: AlertContent?
    var isImporting = false
    /// Optional web import (yt-dlp installed separately).
    var isURLImportPresented = false
    var editingInfoID: UUID?
    var urlImportTask: Task<Void, Never>?
    /// True while the leveled vocals copy is being rendered.
    var isLevelingVocals = false
    var backingTask: Task<Void, Never>?
    /// yt-dlp, usable only together with FFmpeg (audio is decoded to WAV).
    var ytDlp: URL? { ToolLocator.ffmpeg() == nil ? nil : ToolLocator.ytDlp() }
    private(set) var importInProgress = false
    private(set) var exportInProgress = false

    let paths: AppPaths
    let manager: LibraryManager
    let importer: AudioImporter
    private let client: WorkerClient?
    private var saveMixerTask: Task<Void, Never>?
    private var savePracticeTask: Task<Void, Never>?
    private var waveformTask: Task<Void, Never>?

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
                                              info: Bundle.main.infoDictionary, resources: Bundle.main.resourceURL) {
            client = WorkerClient(launch: launch)
        } else {
            client = nil
            workerStatus = .unavailable(String(localized: "The AI worker is not configured. See README → Worker setup.", bundle: .appStrings))
        }
        player.onPlaybackFinished = { [weak self] in
            self?.studio.stopRecording()
            self?.studio.playbackStopped()
            self?.isPlaying = false
        }
        studio.app = self
        reloadSongs()
        studio.refreshStats()
        NotificationCenter.default.addObserver(forName: NSApplication.willTerminateNotification, object: nil,
                                               queue: .main) { [weak self] _ in
            MainActor.assumeIsolated { self?.studio.finishSession() }
        }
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
        if let lastImported { query.clearFilters(); selectedSongID = lastImported.id }
        if !failures.isEmpty {
            alert = AlertContent(title: String(localized: "Some files could not be imported", bundle: .appStrings),
                                 message: failures.joined(separator: "\n"))
        }
    }

    /// Song whose title / artist / album sheet is open.
    var editingInfo: Song? {
        get { editingInfoID.flatMap { id in songs.first { $0.id == id } } }
        set { editingInfoID = newValue?.id }
    }

    func updateInfo(of song: Song, title: String, artist: String, album: String) {
        guard let current = songs.first(where: { $0.id == song.id }) else { return }
        do { save(try current.withInfo(title: title, artist: artist, album: album)) } catch { show(error) }
    }

    func toggleFavorite(_ song: Song) {
        var updated = song
        updated.isFavorite.toggle()
        save(updated)
    }

    private(set) var backingUpSongID: UUID?

    func canChangeSongFiles(_ song: Song) -> Bool {
        job?.songID != song.id && backingUpSongID == nil && !studio.isProcessingTake && !studio.isRecording
    }

    func backupAndDelete(_ song: Song) {
        let panel = NSOpenPanel()
        panel.canChooseDirectories = true
        panel.canChooseFiles = false
        panel.canCreateDirectories = true
        panel.prompt = String(localized: "Save Takes and Remove", bundle: .appStrings)
        guard panel.runModal() == .OK, let parent = panel.url, canChangeSongFiles(song) else { return }
        backingUpSongID = song.id
        let library = manager
        Task {
            do {
                let folder = try await Task.detached(priority: .userInitiated) {
                    try library.backupTakes(of: song, in: parent)
                }.value
                backingUpSongID = nil
                delete(song)
                NSWorkspace.shared.activateFileViewerSelecting([folder])
            } catch {
                backingUpSongID = nil
                alert = AlertContent(title: String(localized: "Song kept in library", bundle: .appStrings),
                                     message: error.localizedDescription)
            }
        }
    }

    func delete(_ song: Song) {
        guard canChangeSongFiles(song), songs.first(where: { $0.id == song.id })?.takes == song.takes else {
            alert = AlertContent(title: String(localized: "Song kept in library", bundle: .appStrings),
                                 message: String(localized: "Check your recordings and try again.", bundle: .appStrings))
            return
        }
        do {
            try manager.delete(song)
            if loadedSongID == song.id { unloadPlayer() }
            if selectedSongID == song.id { selectedSongID = nil }
        } catch { show(error) }
        reloadSongs()
    }

    func deleteStems(of song: Song) {
        guard canChangeSongFiles(song) else { return }
        if loadedSongID == song.id { unloadPlayer() }
        do { save(try manager.deleteStems(of: song)) } catch { show(error) }
    }

    func artworkURL(for song: Song) -> URL? { manager.artworkURL(for: song) }

    func save(_ song: Song) {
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
            if let goal = selection.availableGoals.first { chooseGoal(goal) }
            workerStatus = .ready(info)
            log.info("Worker ready on \(info.device, privacy: .public)")
        } catch {
            workerStatus = .unavailable(error.localizedDescription)
            log.error("Worker unavailable: \(error.localizedDescription, privacy: .public)")
        }
    }

    func transcribeVocals(for song: Song, language: String) async throws -> String {
        guard let client, let input = manager.stemURLs(for: song)[.vocals] else {
            throw TranscriptionError.unavailable
        }
        let words = try await client.transcribe(input: input, language: language)
        return try Lyrics.transcribed(words, duration: song.durationSeconds)
    }

    func startSeparation(for song: Song) {
        guard job == nil, canChangeSongFiles(song), let client, let model = selection.model(for: mode, tier: quality),
              var song = songs.first(where: { $0.id == song.id }) else { return }
        var bookmark: PlaybackBookmark?
        if loadedSongID == song.id {
            bookmark = PlaybackBookmark(songID: song.id, position: player.currentTime, loop: loop, wasPlaying: isPlaying)
            saveMixerTask?.cancel()
            savePracticeTask?.cancel()
            song.mixer = mixer
            song.practice = practice
            save(song)
            unloadPlayer()
        }
        let service = SeparationService(client: client, store: manager.store, paths: paths)
        let quality = self.quality
        let preset = practiceGoal?.preset ?? .originalMix
        job = Job(songID: song.id, modelName: model.displayName, started: Date())
        job?.task = Task {
            do {
                let updated = try await service.separate(song: song, model: model, quality: quality, initialPreset: preset) { update in
                    Task { @MainActor in self.apply(update) }
                }
                job = nil
                save(updated)
                models = (try? await client.listModels()) ?? models
                if selectedSongID == updated.id { loadPlayer(for: updated) }
            } catch {
                job = nil
                if let selectedSong, selectedSong.id == song.id, selectedSong.hasStems {
                    loadPlayer(for: selectedSong)
                    if let bookmark, bookmark.canRestore(selection: selectedSong), loadedSongID == song.id {
                        setLoop(bookmark.loop)
                        seek(to: bookmark.position)
                        if bookmark.wasPlaying { togglePlayback() }
                    }
                }
                if case WorkerClientError.cancelled = error { return }
                alert = AlertContent(title: String(localized: "Separation failed", bundle: .appStrings),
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
        studio.stopRecording()
        studio.finishSession()
        do {
            backingTask?.cancel()
            backingTask = nil
            try player.load(stems: manager.stemURLs(for: song))
            let state = song.mixer ?? MixerState(stems: Array(song.stems.keys))
            mixer = state
            player.apply(state)
            practice = song.practice
            player.rate = practice.rate
            player.pitchSemitones = practice.pitchSemitones
            loop = nil
            player.loop = nil
            loadedSongID = song.id
            isPlaying = false
            reloadTakes()
            loadWaveform(for: song)
            prepareAnalysis(for: song)
            if state.stabilizeBacking { playBacking(stabilized: true, for: song) }
            if state.vocalLeveling { playVocals(leveled: true, for: song) }
        } catch {
            unloadPlayer()
            show(error)
        }
    }

    func unloadPlayer() {
        studio.stopRecording()
        studio.finishSession()
        backingTask?.cancel()
        backingTask = nil
        player.unload()
        loadedSongID = nil
        mixer = nil
        isPlaying = false
        waveform = []
        loop = nil
        waveformTask?.cancel()
        analysisTask?.cancel()
        clickTask?.cancel()
        analysis = nil
        analysisInProgress = false
    }

    private func loadWaveform(for song: Song) {
        waveformTask?.cancel()
        waveform = []
        let urls = Array(manager.stemURLs(for: song).values)
        let cache = paths.songDirectory(for: song.id)
            .appendingPathComponent("waveform-\(song.stems.values.sorted().first.map { ($0 as NSString).deletingLastPathComponent.replacingOccurrences(of: "/", with: "-") } ?? "none").json")
        waveformTask = Task {
            let peaks = await Task.detached(priority: .utility) { () -> [Float] in
                if let data = try? Data(contentsOf: cache), let cached = try? JSONDecoder().decode([Float].self, from: data) {
                    return cached
                }
                let peaks = (try? Waveform.peaks(of: urls, bins: 1600)) ?? []
                if !peaks.isEmpty, let data = try? JSONEncoder().encode(peaks) { try? data.write(to: cache) }
                return peaks
            }.value
            if !Task.isCancelled, loadedSongID == song.id { waveform = peaks }
        }
    }

    // MARK: - Practice: speed, pitch, loops

    func setRate(_ rate: Float) {
        studio.stopRecording()
        player.rate = rate
        practice.rate = player.rate
        persistPractice()
    }

    func setPitch(_ semitones: Float) {
        studio.stopRecording()
        player.pitchSemitones = semitones.rounded()
        practice.pitchSemitones = player.pitchSemitones
        persistPractice()
    }

    func persistPractice() {
        guard let id = loadedSongID else { return }
        let settings = practice
        savePracticeTask?.cancel()
        savePracticeTask = Task { [weak self] in
            try? await Task.sleep(for: .milliseconds(400))
            guard !Task.isCancelled, let self, var song = self.songs.first(where: { $0.id == id }) else { return }
            song.practice = settings
            self.save(song)
        }
    }

    func setLoop(_ region: LoopRegion?) {
        if region != nil { studio.stopRecording() }
        loop = region
        player.loop = region
    }

    /// Marks A or B at the playhead; the other end defaults to ±4 s.
    func markLoopStart() {
        let now = player.currentTime
        setLoop(LoopRegion(start: now, end: max(loop?.end ?? 0, now + 4)).flatMap(clamped))
    }

    func markLoopEnd() {
        let now = player.currentTime
        setLoop(LoopRegion(start: min(loop?.start ?? .infinity, max(0, now - 4)), end: now).flatMap(clamped))
    }

    private func clamped(_ region: LoopRegion) -> LoopRegion? {
        LoopRegion(start: max(0, region.start), end: min(player.duration, region.end))
    }

    func saveCurrentLoop() {
        guard let loop, let id = loadedSongID, var song = songs.first(where: { $0.id == id }) else { return }
        song.loops.append(SavedLoop(name: song.nextLoopName(prefix: String(localized: "Loop", bundle: .appStrings)), region: loop))
        save(song)
    }

    func activate(_ saved: SavedLoop) {
        setLoop(saved.region)
        seek(to: saved.region.start)
        if !player.isPlaying { togglePlayback() }
    }

    func rename(_ saved: SavedLoop, to name: String, in song: Song) {
        let trimmed = name.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty, var current = songs.first(where: { $0.id == song.id }),
              let index = current.loops.firstIndex(where: { $0.id == saved.id }) else { return }
        current.loops[index].name = trimmed
        save(current)
    }

    func delete(_ saved: SavedLoop, in song: Song) {
        guard var current = songs.first(where: { $0.id == song.id }) else { return }
        current.loops.removeAll { $0.id == saved.id }
        save(current)
    }

    func applyPreset(_ preset: PracticePreset) {
        updateMixer { $0 = preset.apply(to: $0) }
    }

    func togglePlayback() {
        guard loadedSongID != nil else { return }
        if player.isPlaying {
            studio.stopRecording()
            player.pause()
            studio.playbackStopped()
        } else {
            player.play()
            markPracticed()
            if let id = loadedSongID { studio.playbackStarted(song: id) }
        }
        isPlaying = player.isPlaying
    }

    func stopPlayback() {
        studio.stopRecording()
        player.stop()
        studio.playbackStopped()
        isPlaying = false
    }

    func seek(to time: TimeInterval) {
        studio.stopRecording()
        player.seek(to: time)
    }

    // MARK: - Takes

    /// Hands the loaded song's takes and their levels to the player.
    func reloadTakes() {
        guard let id = loadedSongID, let song = songs.first(where: { $0.id == id }) else { return }
        do {
            try player.setTakes(manager.takeURLs(for: song))
            player.setTakeVolumes(Dictionary(uniqueKeysWithValues: song.takes.map { ($0.id, $0.effectiveVolume) }))
        } catch {
            show(error)
        }
    }

    func updateTake(_ take: Take, in song: Song, _ change: (inout Take) -> Void) {
        guard var current = songs.first(where: { $0.id == song.id }),
              let index = current.takes.firstIndex(where: { $0.id == take.id }) else { return }
        change(&current.takes[index])
        save(current)
        if current.id == loadedSongID {
            player.setTakeVolumes(Dictionary(uniqueKeysWithValues: current.takes.map { ($0.id, $0.effectiveVolume) }))
        }
    }

    func deleteTake(_ take: Take, in song: Song) {
        guard let current = songs.first(where: { $0.id == song.id }) else { return }
        do {
            _ = try manager.deleteTake(take, from: current)
            reloadSongs()
            if current.id == loadedSongID { reloadTakes() }
        } catch {
            show(error)
        }
    }

    func updateMixer(_ transform: (inout MixerState) -> Void) {
        guard var state = mixer, let id = loadedSongID else { return }
        let previous = state
        transform(&state)
        mixer = state
        player.apply(state)
        if let song = songs.first(where: { $0.id == id }) {
            if state.stabilizeBacking != previous.stabilizeBacking {
                playBacking(stabilized: state.stabilizeBacking, for: song)
            }
            if state.vocalLeveling != previous.vocalLeveling {
                playVocals(leveled: state.vocalLeveling, for: song)
            }
        }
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

    /// Render exports at the current practice speed and pitch.
    var exportWithPracticeSettings = false
    /// FFmpeg for MP3 export, if installed (optional).
    let mp3Encoder = ToolLocator.ffmpeg()

    private func exportMixer(for song: Song) -> MixerState? {
        (loadedSongID == song.id ? mixer : song.mixer) ?? (song.hasStems ? MixerState(stems: Array(song.stems.keys)) : nil)
    }

    private var exportTempo: (rate: Float, pitch: Float) {
        exportWithPracticeSettings ? (practice.rate, practice.pitchSemitones) : (1, 0)
    }

    func export(_ song: Song, selection: ExportSelection, format: ExportFormat) {
        guard let base = exportMixer(for: song) else { return }
        let tempo = exportTempo
        let panel = NSSavePanel()
        panel.allowedContentTypes = [UTType(filenameExtension: format.fileExtension) ?? .audio]
        panel.nameFieldStringValue = selection.fileName(song: song.title, format: format, speed: tempo.rate)
        panel.canCreateDirectories = true
        guard panel.runModal() == .OK, let destination = panel.url else { return }
        runExport(song, jobs: [(selection.mixer(from: base), destination)], format: format, tempo: tempo,
                  reveal: destination)
    }

    /// Every stem as its own file, in a new folder (existing files are never replaced).
    func exportAllStems(_ song: Song, format: ExportFormat) {
        guard let base = exportMixer(for: song) else { return }
        let tempo = exportTempo
        let panel = NSOpenPanel()
        panel.canChooseDirectories = true
        panel.canChooseFiles = false
        panel.canCreateDirectories = true
        panel.prompt = String(localized: "Export Here", bundle: .appStrings)
        guard panel.runModal() == .OK, let parent = panel.url else { return }
        var folder = parent.appendingPathComponent("\(song.title) - Stems", isDirectory: true)
        var n = 2
        while FileManager.default.fileExists(atPath: folder.path) {
            folder = parent.appendingPathComponent("\(song.title) - Stems \(n)", isDirectory: true); n += 1
        }
        do { try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: false) } catch { show(error); return }
        let jobs = base.stems.map { kind in
            (ExportSelection.stem(kind).mixer(from: base),
             folder.appendingPathComponent(ExportSelection.stem(kind).fileName(song: song.title, format: format, speed: tempo.rate)))
        }
        runExport(song, jobs: jobs, format: format, tempo: tempo, reveal: folder)
    }

    private func runExport(_ song: Song, jobs: [(MixerState, URL)], format: ExportFormat,
                           tempo: (rate: Float, pitch: Float), reveal: URL) {
        let stems = manager.stemURLs(for: song)
        let encoder = mp3Encoder
        exportInProgress = true
        Task {
            let result = await Task.detached(priority: .userInitiated) { () -> Result<[ExportReport], Error> in
                Result {
                    try jobs.map { mix, url in
                        try MixdownExporter.export(stems: stems, mixer: mix, to: url, format: format,
                                                   rate: tempo.rate, pitchSemitones: tempo.pitch, encoder: encoder)
                    }
                }
            }.value
            exportInProgress = false
            switch result {
            case .success(let reports):
                if let lowest = reports.map(\.normalizationGain).min(), lowest < 1 {
                    alert = AlertContent(title: String(localized: "Export complete", bundle: .appStrings),
                                         message: String(format: String(localized: "The mix would have clipped, so it was lowered by %.1f dB.", bundle: .appStrings), -20 * log10(lowest)))
                }
                NSWorkspace.shared.activateFileViewerSelecting([reveal])
            case .failure(let error):
                show(error)
            }
        }
    }

    // MARK: - Saved mixes

    func saveCurrentMix() {
        guard let mixer, let id = loadedSongID, var song = songs.first(where: { $0.id == id }) else { return }
        song.mixes.append(SavedMix(name: song.nextMixName(prefix: String(localized: "Mix", bundle: .appStrings)), mixer: mixer))
        save(song)
    }

    func apply(_ mix: SavedMix) {
        updateMixer { $0 = $0.applying(mix) }
    }

    func rename(_ mix: SavedMix, to name: String, in song: Song) {
        let trimmed = name.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty, var current = songs.first(where: { $0.id == song.id }),
              let index = current.mixes.firstIndex(where: { $0.id == mix.id }) else { return }
        current.mixes[index].name = trimmed
        save(current)
    }

    func delete(_ mix: SavedMix, in song: Song) {
        guard var current = songs.first(where: { $0.id == song.id }) else { return }
        current.mixes.removeAll { $0.id == mix.id }
        save(current)
    }

    // MARK: - Helpers

    func revealWorkerLog() {
        NSWorkspace.shared.activateFileViewerSelecting([paths.logs.appendingPathComponent("worker.log")])
    }

    func show(_ error: Error) {
        log.error("\(error.localizedDescription, privacy: .public)")
        alert = AlertContent(title: String(localized: "Something went wrong", bundle: .appStrings),
                             message: error.localizedDescription)
    }
}

enum SidebarItem: Hashable {
    case section(LibrarySection)
    case artist(String)
    case statistics
}

struct AlertContent: Identifiable {
    let id = UUID()
    var title: String
    var message: String
    var offerLog = false
}
