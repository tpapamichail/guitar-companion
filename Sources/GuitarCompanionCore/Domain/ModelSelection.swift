/// Which separation modes and quality presets the installed catalog can
/// actually deliver. The UI never offers anything outside this.
public struct ModelSelection: Sendable {
    public let models: [SeparationModel]

    public init(models: [SeparationModel]) { self.models = models }

    public var availableModes: [SeparationMode] {
        [.vocals, .band4, .band6].filter { mode in models.contains { $0.mode == mode } }
    }

    public func availableTiers(for mode: SeparationMode) -> [QualityTier] {
        QualityTier.allCases.filter { tier in models.contains { $0.mode == mode && $0.qualityTiers.contains(tier) } }
    }

    public func model(for mode: SeparationMode, tier: QualityTier) -> SeparationModel? {
        models.first { $0.mode == mode && $0.qualityTiers.contains(tier) }
    }
}
