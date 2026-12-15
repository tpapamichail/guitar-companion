import Foundation
import Testing
@testable import GuitarCompanionCore

@Suite struct WorkerLocatorTests {
    let paths = AppPaths(root: URL(fileURLWithPath: "/tmp/gc-root"))

    @Test func environmentOverrideWins() throws {
        let launch = try #require(WorkerLocator.launch(paths: paths,
            environment: ["GC_WORKER_PYTHON": "/env/python", "HOME": "/Users/x"],
            info: ["GCWorkerPython": "/plist/python"]))
        #expect(launch.executable.path == "/env/python")
    }

    @Test func fallsBackToInfoPlist() throws {
        let launch = try #require(WorkerLocator.launch(paths: paths, environment: [:], info: ["GCWorkerPython": "/plist/python"]))
        #expect(launch.executable.path == "/plist/python")
    }

    @Test func returnsNilWhenUnconfigured() {
        #expect(WorkerLocator.launch(paths: paths, environment: [:], info: nil) == nil)
    }

    @Test func launchesIsolatedModuleWithModelDirectory() throws {
        let launch = try #require(WorkerLocator.launch(paths: paths, environment: ["GC_WORKER_PYTHON": "/p"], info: nil))
        #expect(launch.arguments == ["-I", "-m", "gc_worker", "--model-dir", "/tmp/gc-root/Models"])
        #expect(launch.stderrLog == URL(fileURLWithPath: "/tmp/gc-root/Logs/worker.log"))
    }

    @Test func environmentIsMinimalAndPrivate() throws {
        let launch = try #require(WorkerLocator.launch(paths: paths,
            environment: ["GC_WORKER_PYTHON": "/p", "HOME": "/Users/x", "SECRET_TOKEN": "s"], info: nil))
        let env = try #require(launch.environment)
        #expect(env["SECRET_TOKEN"] == nil)
        #expect(env["HOME"] == "/Users/x")
        #expect(env["HF_HUB_DISABLE_TELEMETRY"] == "1")
        #expect(env["PATH"]?.contains("/opt/homebrew/bin") == true)  // ffmpeg for the separator
    }
}
