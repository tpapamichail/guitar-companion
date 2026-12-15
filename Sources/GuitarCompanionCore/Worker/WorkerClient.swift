import Foundation

/// How to start the worker. Arguments are passed directly to the executable
/// (no shell), so paths and user strings are never interpreted.
public struct WorkerLaunch: Sendable, Equatable {
    public var executable: URL
    public var arguments: [String]
    public var environment: [String: String]?
    public var stderrLog: URL?

    public init(executable: URL, arguments: [String], environment: [String: String]? = nil, stderrLog: URL? = nil) {
        self.executable = executable
        self.arguments = arguments
        self.environment = environment
        self.stderrLog = stderrLog
    }
}

public enum SeparationUpdate: Equatable, Sendable {
    case stage(SeparationStage)
    case progress(Double, stage: SeparationStage)
    case finished([StemKind: URL], elapsed: Double)
}

public enum WorkerClientError: Error, Equatable, LocalizedError {
    case launchFailed(String)
    case workerExited(status: Int32)
    case worker(code: String, message: String)
    case cancelled
    case unexpectedResponse

    public var errorDescription: String? {
        switch self {
        case .launchFailed(let why): "The separation worker could not be started: \(why)"
        case .workerExited(let status): "The separation worker stopped unexpectedly (status \(status))."
        case .worker(let code, let message): "Separation failed (\(code)): \(message)"
        case .cancelled: "Separation was cancelled."
        case .unexpectedResponse: "The separation worker sent an unexpected response."
        }
    }
}

public struct SeparationJob: Sendable {
    public let id: String
    public let updates: AsyncThrowingStream<SeparationUpdate, Error>
}

/// Owns the worker child process. The process is launched lazily and
/// relaunched after it exits, so a crash only fails the jobs in flight.
public actor WorkerClient {
    private enum Input: Sendable { case data(Data), eof, exit(Int32) }

    private let launch: WorkerLaunch
    private var process: Process?
    private var stdin: FileHandle?
    private var generation = 0
    private var oneShots: [String: CheckedContinuation<WorkerEvent, Error>] = [:]
    private var jobs: [String: AsyncThrowingStream<SeparationUpdate, Error>.Continuation] = [:]

    public init(launch: WorkerLaunch) {
        self.launch = launch
    }

    // MARK: - Public API

    public func hello() async throws -> WorkerInfo {
        guard case .hello(_, let info) = try await request(.hello(id: Self.newID())) else {
            throw WorkerClientError.unexpectedResponse
        }
        return info
    }

    public func listModels() async throws -> [SeparationModel] {
        guard case .models(_, let models) = try await request(.listModels(id: Self.newID())) else {
            throw WorkerClientError.unexpectedResponse
        }
        return models
    }

    public func transcribe(input: URL, language: String) async throws -> [TranscribedWord] {
        guard Lyrics.transcriptionLanguages.contains(language), try await hello().supportsTranscription else {
            throw TranscriptionError.unavailable
        }
        let id = Self.newID()
        return try await withTaskCancellationHandler {
            try Task.checkCancellation()
            let event = try await request(.transcribe(id: id, input: input, language: language))
            try Task.checkCancellation()
            guard case .transcription(_, let words) = event else { throw WorkerClientError.unexpectedResponse }
            return words
        } onCancel: {
            Task { await self.cancelTranscription(id: id) }
        }
    }

    private func cancelTranscription(id: String) {
        guard let continuation = oneShots.removeValue(forKey: id) else { return }
        cancel(jobID: id)
        continuation.resume(throwing: CancellationError())
    }

    public func separate(input: URL, outputDir: URL, modelID: String) -> SeparationJob {
        let id = Self.newID()
        let (stream, continuation) = AsyncThrowingStream<SeparationUpdate, Error>.makeStream()
        jobs[id] = continuation
        do {
            try send(.separate(id: id, input: input, outputDir: outputDir, modelID: modelID))
        } catch {
            jobs[id] = nil
            continuation.finish(throwing: error)
        }
        return SeparationJob(id: id, updates: stream)
    }

    public func cancel(jobID: String) {
        try? send(.cancel(id: jobID))
    }

    public var isRunning: Bool { process?.isRunning ?? false }

    public func shutdown() async {
        guard let process, process.isRunning else { return }
        try? send(.shutdown(id: Self.newID()))
        for _ in 0..<30 where process.isRunning {
            try? await Task.sleep(for: .milliseconds(100))
        }
        if process.isRunning { process.terminate() }
    }

    // MARK: - Request plumbing

    private func request(_ request: WorkerRequest) async throws -> WorkerEvent {
        try launchIfNeeded()
        return try await withCheckedThrowingContinuation { continuation in
            oneShots[request.id] = continuation
            do {
                try send(request, launching: false)
            } catch {
                oneShots[request.id] = nil
                continuation.resume(throwing: error)
            }
        }
    }

    private func send(_ request: WorkerRequest, launching: Bool = true) throws {
        if launching { try launchIfNeeded() }
        guard let stdin else { throw WorkerClientError.launchFailed("no stdin") }
        do {
            try stdin.write(contentsOf: request.encodedLine())
        } catch {
            throw WorkerClientError.launchFailed("cannot write to worker: \(error.localizedDescription)")
        }
    }

    private func launchIfNeeded() throws {
        if let process, process.isRunning { return }
        signal(SIGPIPE, SIG_IGN)  // a dead worker must surface as an error, not kill the app

        let process = Process()
        process.executableURL = launch.executable
        process.arguments = launch.arguments
        if let environment = launch.environment { process.environment = environment }
        let input = Pipe(), output = Pipe()
        process.standardInput = input
        process.standardOutput = output
        if let log = launch.stderrLog,
           FileManager.default.createFile(atPath: log.path, contents: nil) || FileManager.default.fileExists(atPath: log.path),
           let handle = try? FileHandle(forWritingTo: log) {
            handle.seekToEndOfFile()
            process.standardError = handle
        } else {
            process.standardError = FileHandle.nullDevice
        }

        let (events, sink) = AsyncStream<Input>.makeStream()
        output.fileHandleForReading.readabilityHandler = { handle in
            let data = handle.availableData
            if data.isEmpty {
                handle.readabilityHandler = nil
                sink.yield(.eof)
            } else {
                sink.yield(.data(data))
            }
        }
        process.terminationHandler = { sink.yield(.exit($0.terminationStatus)) }

        do {
            try process.run()
        } catch {
            output.fileHandleForReading.readabilityHandler = nil
            throw WorkerClientError.launchFailed(error.localizedDescription)
        }
        generation += 1
        self.process = process
        self.stdin = input.fileHandleForWriting
        let current = generation
        Task { await self.consume(events, generation: current) }
    }

    private func consume(_ inputs: AsyncStream<Input>, generation: Int) async {
        var buffer = LineBuffer()
        var sawEOF = false
        var exitStatus: Int32?
        for await input in inputs {
            switch input {
            case .data(let data):
                for line in buffer.append(data) { route(WorkerEvent.decode(line: line)) }
            case .eof: sawEOF = true
            case .exit(let status): exitStatus = status
            }
            if sawEOF, let status = exitStatus {
                processExited(status: status, generation: generation)
                return
            }
        }
    }

    private func processExited(status: Int32, generation: Int) {
        guard generation == self.generation else { return }
        process = nil
        stdin = nil
        let error = WorkerClientError.workerExited(status: status)
        for (_, continuation) in oneShots { continuation.resume(throwing: error) }
        for (_, continuation) in jobs { continuation.finish(throwing: error) }
        oneShots.removeAll()
        jobs.removeAll()
    }

    private func route(_ event: WorkerEvent) {
        guard let id = event.requestID else { return }
        if case .accepted = event { return }
        if let oneShot = oneShots.removeValue(forKey: id) {
            if case .error(_, let code, let message) = event {
                oneShot.resume(throwing: WorkerClientError.worker(code: code, message: message))
            } else {
                oneShot.resume(returning: event)
            }
            return
        }
        guard let job = jobs[id] else { return }
        switch event {
        case .status(_, let stage): job.yield(.stage(stage))
        case .progress(_, let stage, let fraction): job.yield(.progress(fraction, stage: stage))
        case .result(_, let stems, let elapsed):
            job.yield(.finished(stems, elapsed: elapsed))
            job.finish()
            jobs[id] = nil
        case .error(_, let code, let message):
            job.finish(throwing: WorkerClientError.worker(code: code, message: message))
            jobs[id] = nil
        case .cancelled:
            job.finish(throwing: WorkerClientError.cancelled)
            jobs[id] = nil
        default: break
        }
    }

    private static func newID() -> String { UUID().uuidString.lowercased() }
}
