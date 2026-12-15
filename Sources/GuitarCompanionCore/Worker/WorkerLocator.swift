import Foundation

/// Resolves how to launch the Python worker.
///
/// Order: `GC_WORKER_PYTHON` environment variable, then the `GCWorkerPython`
/// Info.plist key written by `scripts/build-app.sh`. The worker gets a minimal
/// environment: no inherited secrets, telemetry disabled, Homebrew on PATH so
/// the separator can find ffmpeg.
public enum WorkerLocator {
    public static func launch(paths: AppPaths, environment: [String: String],
                              info: [String: Any]?) -> WorkerLaunch? {
        guard let python = environment["GC_WORKER_PYTHON"] ?? info?["GCWorkerPython"] as? String,
              !python.isEmpty else { return nil }
        var env: [String: String] = [
            "PATH": "/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin",
            "HF_HUB_DISABLE_TELEMETRY": "1",
            "DO_NOT_TRACK": "1",
            "PYTHONUNBUFFERED": "1",
        ]
        if let home = environment["HOME"] { env["HOME"] = home }
        return WorkerLaunch(executable: URL(fileURLWithPath: python),
                            arguments: ["-I", "-m", "gc_worker", "--model-dir", paths.models.path],
                            environment: env,
                            stderrLog: paths.logs.appendingPathComponent("worker.log"))
    }
}
