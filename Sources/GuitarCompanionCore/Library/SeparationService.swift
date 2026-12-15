import Foundation

/// Runs a separation job for a library song and records the result.
/// Cancel by cancelling the calling Task; the worker job is cancelled too.
public struct SeparationService: Sendable {
    private let client: WorkerClient
    private let store: LibraryStore
    private let paths: AppPaths

    public init(client: WorkerClient, store: LibraryStore, paths: AppPaths) {
        self.client = client
        self.store = store
        self.paths = paths
    }

    public func separate(song: Song, model: SeparationModel, quality: QualityTier,
                         initialPreset: PracticePreset = .originalMix,
                         onUpdate: @escaping @Sendable (SeparationUpdate) -> Void) async throws -> Song {
        let songDirectory = paths.songDirectory(for: song.id)
        let jobFolder = "stems/\(UUID().uuidString.lowercased())"
        let output = songDirectory.appendingPathComponent(jobFolder, isDirectory: true)
        try FileManager.default.createDirectory(at: output.deletingLastPathComponent(), withIntermediateDirectories: true)

        let input = songDirectory.appendingPathComponent(song.sourceFileName)
        let job = await client.separate(input: input, outputDir: output, modelID: model.id)
        let client = self.client
        var result: (stems: [StemKind: URL], elapsed: Double)?
        try await withTaskCancellationHandler {
            for try await update in job.updates {
                onUpdate(update)
                if case .finished(let stems, let elapsed) = update { result = (stems, elapsed) }
            }
        } onCancel: {
            Task { await client.cancel(jobID: job.id) }
        }
        // A cancelled Task ends the stream silently rather than throwing.
        if Task.isCancelled { throw WorkerClientError.cancelled }
        guard let result else { throw WorkerClientError.unexpectedResponse }

        // Edits made while the worker was busy belong to the same song.
        var updated = try store.allSongs().first { $0.id == song.id } ?? song
        let previousFolders = Set(song.stems.values.map { ($0 as NSString).deletingLastPathComponent })
        updated.stems = result.stems.mapValues { "\(jobFolder)/\($0.lastPathComponent)" }
        updated.separation = SeparationRecord(modelID: model.id, modelName: model.displayName, quality: quality,
                                              date: Date(), elapsedSeconds: result.elapsed)
        let mixer = MixerState(stems: Array(result.stems.keys))
        updated.mixer = initialPreset.missingStems(in: mixer.stems).isEmpty ? initialPreset.apply(to: mixer) : mixer
        if initialPreset == .withoutVocals, mixer.stems.contains(.vocals) {
            updated.mixer?.stabilizeBacking = true
        }
        try store.upsert(updated)

        for folder in previousFolders where folder != jobFolder && folder.hasPrefix("stems/") {
            try? FileManager.default.removeItem(at: songDirectory.appendingPathComponent(folder))
        }
        return updated
    }
}
