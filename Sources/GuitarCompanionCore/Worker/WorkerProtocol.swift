import Foundation

// Swift side of the JSON Lines protocol. See docs/WORKER_PROTOCOL.md.

public enum WorkerRequest: Sendable {
    case hello(id: String)
    case listModels(id: String)
    case separate(id: String, input: URL, outputDir: URL, modelID: String)
    case transcribe(id: String, input: URL, language: String)
    case cancel(id: String)
    case shutdown(id: String)

    public var id: String {
        switch self {
        case .hello(let id), .listModels(let id), .cancel(let id), .shutdown(let id): id
        case .separate(let id, _, _, _), .transcribe(let id, _, _): id
        }
    }

    public func encodedLine() throws -> Data {
        var object: [String: String]
        switch self {
        case .hello(let id): object = ["type": "hello", "id": id]
        case .listModels(let id): object = ["type": "list_models", "id": id]
        case .cancel(let id): object = ["type": "cancel", "id": id]
        case .shutdown(let id): object = ["type": "shutdown", "id": id]
        case let .transcribe(id, input, language):
            object = ["type": "transcribe", "id": id, "input": input.path, "language": language]
        case let .separate(id, input, outputDir, modelID):
            object = ["type": "separate", "id": id, "input": input.path,
                      "output_dir": outputDir.path, "model": modelID]
        }
        var data = try JSONSerialization.data(withJSONObject: object, options: [.sortedKeys, .withoutEscapingSlashes])
        data.append(UInt8(ascii: "\n"))
        return data
    }
}

public struct WorkerInfo: Equatable, Sendable {
    public var protocolVersion: Int
    public var device: String
    public var separatorVersion: String?
    public var supportsTranscription = false
}

public struct SeparationModel: Equatable, Sendable, Identifiable, Codable {
    public var id: String
    public var displayName: String
    public var architecture: String
    public var mode: SeparationMode
    public var stems: [StemKind]
    public var qualityTiers: [QualityTier]
    public var approxDownloadMB: Int
    public var licenseNote: String
    public var isInstalled: Bool
    /// First use converts a PyTorch checkpoint (one-time download + conversion).
    public var requiresConversion: Bool = false
    /// False when the model cannot run in this worker setup (e.g. converter missing).
    public var isAvailable: Bool = true

    public init(id: String, displayName: String, architecture: String, mode: SeparationMode,
                stems: [StemKind], qualityTiers: [QualityTier], approxDownloadMB: Int,
                licenseNote: String, isInstalled: Bool, requiresConversion: Bool = false, isAvailable: Bool = true) {
        self.id = id
        self.displayName = displayName
        self.architecture = architecture
        self.mode = mode
        self.stems = stems
        self.qualityTiers = qualityTiers
        self.approxDownloadMB = approxDownloadMB
        self.licenseNote = licenseNote
        self.isInstalled = isInstalled
        self.requiresConversion = requiresConversion
        self.isAvailable = isAvailable
    }

    public init(from decoder: Decoder) throws {
        let c = try decoder.container(keyedBy: CodingKeys.self)
        id = try c.decode(String.self, forKey: .id)
        displayName = try c.decode(String.self, forKey: .displayName)
        architecture = try c.decode(String.self, forKey: .architecture)
        mode = try c.decode(SeparationMode.self, forKey: .mode)
        stems = try c.decode([StemKind].self, forKey: .stems)
        qualityTiers = try c.decode([QualityTier].self, forKey: .qualityTiers)
        approxDownloadMB = try c.decode(Int.self, forKey: .approxDownloadMB)
        licenseNote = try c.decode(String.self, forKey: .licenseNote)
        isInstalled = try c.decode(Bool.self, forKey: .isInstalled)
        requiresConversion = try c.decodeIfPresent(Bool.self, forKey: .requiresConversion) ?? false
        isAvailable = try c.decodeIfPresent(Bool.self, forKey: .isAvailable) ?? true
    }

    enum CodingKeys: String, CodingKey {
        case id, architecture, mode, stems
        case displayName = "display_name"
        case qualityTiers = "quality_tiers"
        case approxDownloadMB = "approx_download_mb"
        case licenseNote = "license_note"
        case isInstalled = "installed"
        case requiresConversion = "requires_conversion"
        case isAvailable = "available"
    }
}

public enum SeparationStage: String, Sendable, Equatable {
    case downloadingModel = "downloading_model"
    case loadingModel = "loading_model"
    case separating
    case finalizing
}

public enum WorkerEvent: Equatable, Sendable {
    case hello(id: String, info: WorkerInfo)
    case models(id: String, [SeparationModel])
    case transcription(id: String, words: [TranscribedWord])
    case accepted(id: String)
    case status(id: String, stage: SeparationStage)
    case progress(id: String, stage: SeparationStage, fraction: Double)
    case result(id: String, stems: [StemKind: URL], elapsed: Double)
    case error(id: String?, code: String, message: String)
    case cancelled(id: String)
    case unknown(String)

    public var requestID: String? {
        switch self {
        case .hello(let id, _), .models(let id, _), .accepted(let id), .status(let id, _),
             .progress(let id, _, _), .result(let id, _, _), .cancelled(let id): id
        case .transcription(let id, _): id
        case .error(let id, _, _): id
        case .unknown: nil
        }
    }

    public static func decode(line: Data) -> WorkerEvent {
        let raw = String(decoding: line, as: UTF8.self)
        guard let obj = (try? JSONSerialization.jsonObject(with: line)) as? [String: Any],
              let type = obj["type"] as? String else { return .unknown(raw) }
        let id = obj["id"] as? String
        switch (type, id) {
        case ("hello", let id?):
            return .hello(id: id, info: WorkerInfo(protocolVersion: obj["protocol"] as? Int ?? 0,
                                                   device: obj["mlx_device"] as? String ?? "unknown",
                                                   separatorVersion: obj["separator_version"] as? String,
                                                   supportsTranscription: obj["transcription"] as? Bool ?? false))
        case ("models", let id?):
            guard let list = obj["models"],
                  let data = try? JSONSerialization.data(withJSONObject: list),
                  let models = try? JSONDecoder().decode([SeparationModel].self, from: data)
            else { return .unknown(raw) }
            return .models(id: id, models)
        case ("transcription", let id?):
            struct Payload: Decodable { let words: [TranscribedWord] }
            guard let payload = try? JSONDecoder().decode(Payload.self, from: line) else {
                return .error(id: id, code: "transcription_failed", message: "Invalid transcription")
            }
            return .transcription(id: id, words: payload.words)
        case ("accepted", let id?):
            return .accepted(id: id)
        case ("status", let id?):
            guard let stage = (obj["stage"] as? String).flatMap(SeparationStage.init) else { return .unknown(raw) }
            return .status(id: id, stage: stage)
        case ("progress", let id?):
            guard let fraction = obj["fraction"] as? Double else { return .unknown(raw) }
            let stage = (obj["stage"] as? String).flatMap(SeparationStage.init) ?? .separating
            return .progress(id: id, stage: stage, fraction: fraction)
        case ("result", let id?):
            guard let stems = obj["stems"] as? [String: String] else { return .unknown(raw) }
            var mapped: [StemKind: URL] = [:]
            for (name, path) in stems {
                guard let kind = StemKind(rawValue: name) else { return .unknown(raw) }
                mapped[kind] = URL(fileURLWithPath: path)
            }
            return .result(id: id, stems: mapped, elapsed: obj["elapsed_s"] as? Double ?? 0)
        case ("error", _):
            return .error(id: id, code: obj["code"] as? String ?? "unknown",
                          message: obj["message"] as? String ?? "")
        case ("cancelled", let id?):
            return .cancelled(id: id)
        default:
            return .unknown(raw)
        }
    }
}

/// Accumulates stdout chunks and yields complete, non-empty lines.
public struct LineBuffer: Sendable {
    private var pending = Data()
    public init() {}

    public mutating func append(_ chunk: Data) -> [Data] {
        pending.append(chunk)
        var lines: [Data] = []
        while let newline = pending.firstIndex(of: UInt8(ascii: "\n")) {
            let line = pending[pending.startIndex..<newline]
            if !line.isEmpty { lines.append(Data(line)) }
            pending = Data(pending[(newline + 1)...])
        }
        return lines
    }
}
