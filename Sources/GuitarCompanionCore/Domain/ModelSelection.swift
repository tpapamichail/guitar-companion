/// Which separation modes and quality presets the installed catalog can
/// actually deliver. The UI never offers anything outside this.
public struct ModelSelection: Sendable {
    /// Models that can run now. Unavailable ones are listed separately so the
    /// UI can explain why a mode is missing instead of silently hiding it.
    public let models: [SeparationModel]
    public let unavailableModels: [SeparationModel]

    public init(models: [SeparationModel]) {
        self.models = models.filter(\.isAvailable)
        self.unavailableModels = models.filter { !$0.isAvailable }
    }

    /// Explain missing modes globally, but only show one Studio notice.
    public func unavailableModels(for mode: SeparationMode) -> [SeparationModel] {
        unavailableModels.filter { $0.mode == mode || !$0.qualityTiers.contains(.studio) }
    }

    public var availableModes: [SeparationMode] {
        [.vocals, .band4, .band6].filter { mode in models.contains { $0.mode == mode } }
    }

    public func availableTiers(for mode: SeparationMode) -> [QualityTier] {
        QualityTier.allCases.filter { tier in models.contains { $0.mode == mode && $0.qualityTiers.contains(tier) } }
    }

    public func model(for mode: SeparationMode, tier: QualityTier) -> SeparationModel? {
        models.first { $0.mode == mode && $0.qualityTiers.contains(tier) }
    }

    /// Studio can require several large downloads. Keep it opt-in.
    public func defaultTier(for mode: SeparationMode) -> QualityTier? {
        let tiers = availableTiers(for: mode)
        return tiers.last { $0 != .studio } ?? tiers.last
    }

    /// The preferred tier when the mode offers it, otherwise the usual default.
    public func tier(for mode: SeparationMode, preferring preferred: QualityTier) -> QualityTier? {
        let tiers = availableTiers(for: mode)
        return tiers.contains(preferred) ? preferred : defaultTier(for: mode)
    }
}

/// A musical intent determines both the separation job and the initial routing.
public enum PracticeGoal: CaseIterable, Sendable {
    case playAlong, studyGuitar, backing, rhythm

    public var mode: SeparationMode {
        switch self {
        case .playAlong, .studyGuitar: .band6
        case .backing: .vocals
        case .rhythm: .band4
        }
    }

    public var preset: PracticePreset {
        switch self {
        case .playAlong: .guitarPractice
        case .studyGuitar: .guitarSolo
        case .backing: .withoutVocals
        case .rhythm: .rhythmSection
        }
    }
}

extension ModelSelection {
    public var availableGoals: [PracticeGoal] {
        PracticeGoal.allCases.filter { availableModes.contains($0.mode) }
    }
}
