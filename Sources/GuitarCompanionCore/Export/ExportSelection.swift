import Foundation

/// What to export from a song's stems.
public enum ExportSelection: Hashable, Sendable {
    case currentMix, vocalsOnly, withoutVocals
    case stem(StemKind)

    /// The mixer to render. Vocals/backing ignore solo so the result is what the name says.
    public func mixer(from current: MixerState) -> MixerState {
        var state = current
        switch self {
        case .currentMix:
            return current
        case .vocalsOnly:
            state.stabilizeBacking = false
            for kind in state.stems { state[kind].isSoloed = false; state[kind].isMuted = kind != .vocals }
        case .withoutVocals:
            for kind in state.stems { state[kind].isSoloed = false; state[kind].isMuted = kind == .vocals }
        case .stem(let kind):
            return current.isolating(kind)
        }
        return state
    }

    /// Suggested file name; the speed is noted when the export is not at 100 %.
    public func fileName(song: String, format: ExportFormat, speed: Float) -> String {
        let suffix = switch self {
        case .currentMix: "Mix"
        case .vocalsOnly: "Vocals"
        case .withoutVocals: "Backing"
        case .stem(let kind): kind.rawValue
        }
        let tempo = speed == 1 ? "" : " (\(Int((speed * 100).rounded()))%)"
        return "\(song) - \(suffix)\(tempo).\(format.fileExtension)"
    }
}
