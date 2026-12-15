import Foundation

/// Resolves how to launch the Python worker.
///
/// Order: `GC_WORKER_PYTHON` environment variable (development override), then
/// the self-contained runtime in the app bundle (`Resources/worker/python`,
/// added by `scripts/bundle-worker.sh`), then the `GCWorkerPython` Info.plist
/// key written by `scripts/build-app.sh` for development builds. The worker gets a minimal
/// environment: no inherited secrets, telemetry disabled, Homebrew on PATH so
/// the separator can find ffmpeg.
public enum WorkerLocator {
    public static let embeddedPython = "worker/python/bin/python3"

    public static func launch(paths: AppPaths, environment: [String: String],
                              info: [String: Any]?, resources: URL? = nil) -> WorkerLaunch? {
        let embedded = resources.map { $0.appendingPathComponent(embeddedPython) }
            .flatMap { FileManager.default.isExecutableFile(atPath: $0.path) ? $0.path : nil }
        guard let python = environment["GC_WORKER_PYTHON"] ?? embedded ?? info?["GCWorkerPython"] as? String,
              !python.isEmpty else { return nil }
        let env: [String: String] = [
            "PATH": "/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin",
            "HF_HUB_DISABLE_TELEMETRY": "1",
            "DO_NOT_TRACK": "1",
            "PYTHONUNBUFFERED": "1",
            "HOME": paths.workerHome.path,
        ]
        // Writing .pyc files inside the signed app invalidates the resource seal.
        let flags = python == embedded ? ["-I", "-B"] : ["-I"]
        return WorkerLaunch(executable: URL(fileURLWithPath: python),
                            arguments: flags + ["-m", "gc_worker", "--model-dir", paths.models.path],
                            environment: env,
                            stderrLog: paths.logs.appendingPathComponent("worker.log"))
    }
}
