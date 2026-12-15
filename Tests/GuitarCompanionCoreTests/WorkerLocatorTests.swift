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
        // Libraries in the worker write caches under $HOME; keep them inside the app's folder.
        #expect(env["HOME"] == "/tmp/gc-root/WorkerHome")
        #expect(env["HF_HUB_DISABLE_TELEMETRY"] == "1")
        #expect(env["PATH"]?.contains("/opt/homebrew/bin") == true)  // ffmpeg for the separator
    }

    /// A fake app bundle Resources folder holding `worker/python/bin/python3`.
    func bundledResources() throws -> URL {
        let dir = try makeTempDir()
        let python = dir.appendingPathComponent("worker/python/bin/python3")
        try FileManager.default.createDirectory(at: python.deletingLastPathComponent(), withIntermediateDirectories: true)
        try Data("#!/bin/sh\n".utf8).write(to: python)
        try FileManager.default.setAttributes([.posixPermissions: 0o755], ofItemAtPath: python.path)
        return dir
    }

    @Test func prefersTheEmbeddedRuntimeOverTheDevelopmentPath() throws {
        let resources = try bundledResources(); defer { try? FileManager.default.removeItem(at: resources) }
        let launch = try #require(WorkerLocator.launch(paths: paths, environment: [:],
                                                       info: ["GCWorkerPython": "/plist/python"], resources: resources))
        #expect(launch.executable == resources.appendingPathComponent("worker/python/bin/python3"))
        #expect(launch.arguments.prefix(2) == ["-I", "-B"])  // Keep Python bytecode out of the signed bundle.
    }

    @Test func environmentOverrideStillWinsOverTheEmbeddedRuntime() throws {
        let resources = try bundledResources(); defer { try? FileManager.default.removeItem(at: resources) }
        let launch = try #require(WorkerLocator.launch(paths: paths, environment: ["GC_WORKER_PYTHON": "/env/python"],
                                                       info: nil, resources: resources))
        #expect(launch.executable.path == "/env/python")
    }

    @Test func ignoresAMissingEmbeddedRuntime() throws {
        let empty = try makeTempDir(); defer { try? FileManager.default.removeItem(at: empty) }
        let launch = try #require(WorkerLocator.launch(paths: paths, environment: [:],
                                                       info: ["GCWorkerPython": "/plist/python"], resources: empty))
        #expect(launch.executable.path == "/plist/python")
    }
}
