import Testing
@testable import GuitarCompanionCore

@MainActor
@Suite struct GuitarInputSessionTests {
    private func testRig() throws -> GuitarRig {
        let rig = try GuitarRig(offlineInput: { Array(repeating: 0, count: $0) })
        rig.onDryInput = { _ in }
        rig.onCapture = { _, _ in }
        return rig
    }

    @Test func endingATakeReleasesAutomaticallyOpenedInputAndTuner() async throws {
        let session = GuitarInputSession()
        let input = try testRig()
        let opened = try await session.open(for: .take) { input }
        #expect(opened === input)
        #expect(!session.isManual)
        _ = try input.renderOffline(seconds: 0.1)
        #expect(input.isRunning)
        session.endTake()
        #expect(!input.isRunning)
        #expect(session.rig == nil)
        #expect(input.onCapture == nil && input.onDryInput == nil)
        session.endTake()
        #expect(session.rig == nil)
    }

    @Test func manualInputSurvivesATakeUntilExplicitlyClosed() async throws {
        let session = GuitarInputSession()
        let input = try testRig()
        _ = try await session.open(for: .manual) { input }
        let reused = try await session.open(for: .take) { throw RigError.noInput }
        #expect(reused === input)
        _ = try input.renderOffline(seconds: 0.1)
        session.endTake()
        #expect(input.isRunning)
        #expect(session.rig === input && session.isManual)
        #expect(input.onCapture == nil && input.onDryInput != nil)
        session.close()
        #expect(!input.isRunning)
        #expect(input.onDryInput == nil && session.rig == nil)
    }

    @Test func stoppingWhileWaitingForPermissionCannotOpenTheMicLater() async throws {
        let session = GuitarInputSession()
        let input = try testRig()
        let opened = try await session.open(for: .take) {
            #expect(session.isOpeningForTake)
            session.endTake()
            return input
        }
        #expect(opened == nil && session.rig == nil)
        #expect(!session.isOpeningForTake)
    }

    @Test func deniedOrFailedOpenDoesNotLeaveARecordingPending() async throws {
        let session = GuitarInputSession()
        _ = try await session.open(for: .take) { nil }
        #expect(!session.isOpeningForTake)
        do {
            _ = try await session.open(for: .take) { throw RigError.noInput }
            Issue.record("Expected an unavailable input")
        } catch RigError.noInput {}
        #expect(session.rig == nil && !session.isOpeningForTake)
        let retry = try await session.open(for: .take) { try testRig() }
        #expect(retry != nil)
        session.endTake()
    }
}
