import Observation

/// An input opened for a take lives only until that take ends. An explicit
/// Guitar Input session can also serve the tuner and monitoring between takes.
@MainActor
@Observable
public final class GuitarInputSession {
    public enum Purpose { case manual, take }

    public private(set) var rig: GuitarRig?
    private var purpose: Purpose?
    private var generation = 0

    public var isManual: Bool { purpose == .manual }
    public var isOpeningForTake: Bool { purpose == .take && rig == nil }

    public init() {}

    /// Prepare may suspend for microphone permission or an Audio Unit.
    /// A stop during that interval invalidates the request before engine start.
    public func open(for purpose: Purpose, prepare: () async throws -> GuitarRig?) async throws -> GuitarRig? {
        if let rig { return rig }
        guard self.purpose == nil else { return nil }
        self.purpose = purpose
        let request = generation
        defer {
            if request == generation && rig == nil { self.purpose = nil }
        }
        guard let input = try await prepare(), request == generation, !Task.isCancelled else { return nil }
        try input.start()
        rig = input
        return input
    }

    public func endTake() {
        if purpose == .take {
            close()
        } else {
            rig?.onCapture = nil
        }
    }

    public func close() {
        generation += 1
        rig?.onCapture = nil
        rig?.onDryInput = nil
        rig?.stop()
        rig = nil
        purpose = nil
    }
}
