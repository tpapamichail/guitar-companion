import Foundation
import Testing
@testable import GuitarCompanionCore

func stubClient() -> WorkerClient {
    WorkerClient(launch: WorkerLaunch(executable: URL(fileURLWithPath: "/usr/bin/python3"),
                                      arguments: ["-I", fixture("stub_worker.py").path]))
}

func collect(_ stream: AsyncThrowingStream<SeparationUpdate, Error>) async -> ([SeparationUpdate], Error?) {
    var updates: [SeparationUpdate] = []
    do {
        for try await update in stream { updates.append(update) }
        return (updates, nil)
    } catch {
        return (updates, error)
    }
}

@Suite(.timeLimit(.minutes(1))) struct WorkerClientTests {
    @Test func helloReturnsWorkerInfo() async throws {
        let client = stubClient()
        let info = try await client.hello()
        #expect(info == WorkerInfo(protocolVersion: 1, device: "gpu:0", separatorVersion: "stub", supportsTranscription: true))
        await client.shutdown()
    }

    @Test func listModels() async throws {
        let client = stubClient()
        #expect(try await client.listModels().map(\.id) == ["ok"])
        await client.shutdown()
    }

    @Test func separationStreamsStagesProgressAndResult() async throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let client = stubClient()
        let input = dir.appendingPathComponent("weird name; rm -rf ~ $(x).wav")
        let job = await client.separate(input: input, outputDir: dir.appendingPathComponent("out"), modelID: "ok")
        let (updates, error) = await collect(job.updates)
        #expect(error == nil)
        #expect(updates.first == .stage(.loadingModel))
        #expect(updates.contains(.progress(1.0, stage: .separating)))
        guard case .finished(let stems, _) = updates.last else { Issue.record("no result: \(updates)"); return }
        #expect(stems[.vocals] == dir.appendingPathComponent("out/vocals.wav"))
        await client.shutdown()
    }

    @Test func cancellingAJobEndsTheStreamWithCancelled() async throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let client = stubClient()
        let job = await client.separate(input: dir.appendingPathComponent("a.wav"),
                                        outputDir: dir.appendingPathComponent("o"), modelID: "slow")
        var gotProgress = false
        do {
            for try await update in job.updates {
                if case .progress = update, !gotProgress {
                    gotProgress = true
                    await client.cancel(jobID: job.id)
                }
            }
            Issue.record("stream finished without cancellation")
        } catch {
            #expect(error as? WorkerClientError == .cancelled)
        }
        #expect(gotProgress)
        await client.shutdown()
    }

    @Test func workerErrorIsSurfaced() async throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let client = stubClient()
        let job = await client.separate(input: dir.appendingPathComponent("a.wav"),
                                        outputDir: dir.appendingPathComponent("o"), modelID: "fail")
        let (_, error) = await collect(job.updates)
        #expect(error as? WorkerClientError == .worker(code: "separation_failed", message: "boom"))
        await client.shutdown()
    }

    @Test func crashedWorkerFailsTheJobAndIsRelaunchedOnNextRequest() async throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let client = stubClient()
        let job = await client.separate(input: dir.appendingPathComponent("a.wav"),
                                        outputDir: dir.appendingPathComponent("o"), modelID: "crash")
        let (_, error) = await collect(job.updates)
        #expect(error as? WorkerClientError == .workerExited(status: 3))
        let info = try await client.hello()
        #expect(info.device == "gpu:0")
        await client.shutdown()
    }

    @Test func launchFailureIsReported() async {
        let client = WorkerClient(launch: WorkerLaunch(executable: URL(fileURLWithPath: "/nonexistent/python"), arguments: []))
        await #expect(throws: WorkerClientError.self) { try await client.hello() }
    }
}
