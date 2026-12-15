/// Built-in practice mixes. A preset only changes which stems are audible;
/// the user's volumes and pans are kept. Anything else is a custom mix.
public enum PracticePreset: String, CaseIterable, Codable, Sendable {
    case originalMix, vocalsOnly, guitarPractice, rhythmSection, guitarSolo, withoutVocals

    /// Stems that must exist for the preset to make sense.
    public var requiredStems: [StemKind] {
        switch self {
        case .originalMix: []
        case .vocalsOnly, .withoutVocals: [.vocals]
        case .guitarPractice, .guitarSolo: [.guitar]
        case .rhythmSection: [.drums, .bass]
        }
    }

    public func missingStems(in stems: [StemKind]) -> [StemKind] {
        requiredStems.filter { !stems.contains($0) }
    }

    public func isAudible(_ kind: StemKind) -> Bool {
        switch self {
        case .originalMix: true
        case .vocalsOnly: kind == .vocals
        case .withoutVocals: kind != .vocals
        case .guitarPractice: kind != .guitar
        case .rhythmSection: kind == .drums || kind == .bass
        case .guitarSolo: kind == .guitar
        }
    }

    public func apply(to mixer: MixerState) -> MixerState {
        var result = mixer
        for kind in mixer.stems {
            result[kind].isSoloed = false
            result[kind].isMuted = !isAudible(kind)
        }
        return result
    }

    /// The preset whose audible set equals the mixer's, if any.
    public static func matching(_ mixer: MixerState) -> PracticePreset? {
        allCases.first { preset in
            preset.missingStems(in: mixer.stems).isEmpty
                && mixer.stems.allSatisfy { preset.isAudible($0) == mixer.isRouted($0) }
        }
    }
}

extension PracticePreset {
    public static func quickMixes(for stems: [StemKind]) -> [Self] {
        let choices: [Self] = stems.contains(.guitar)
            ? [.originalMix, .guitarPractice, .guitarSolo]
            : [.originalMix, stems.contains(.instrumental) ? .withoutVocals : .rhythmSection, .vocalsOnly]
        return choices.filter { $0.missingStems(in: stems).isEmpty }
    }
}
