import Testing
@testable import GuitarCompanionCore

@Suite struct ModelSelectionTests {
    func model(_ id: String, _ mode: SeparationMode, _ tiers: [QualityTier]) -> SeparationModel {
        SeparationModel(id: id, displayName: id, architecture: "x", mode: mode, stems: [.vocals],
                        qualityTiers: tiers, approxDownloadMB: 1, licenseNote: "", isInstalled: false)
    }

    @Test func onlyModesOfferedByAModelAreAvailable() {
        let s = ModelSelection(models: [model("a", .vocals, [.balanced])])
        #expect(s.availableModes == [.vocals])
    }

    @Test func tiersAreTheUnionForTheModeInCanonicalOrder() {
        let s = ModelSelection(models: [model("a", .vocals, [.max]), model("b", .vocals, [.fast]), model("c", .band4, [.balanced])])
        #expect(s.availableTiers(for: .vocals) == [.fast, .max])
    }

    @Test func unavailableModelsDoNotOfferTheirMode() {
        var sw = model("sw", .band6, [.balanced]); sw.isAvailable = false
        let s = ModelSelection(models: [model("a", .vocals, [.balanced]), sw])
        #expect(s.availableModes == [.vocals])
        #expect(s.unavailableModels.map(\.id) == ["sw"])
    }

    @Test func picksTheModelForModeAndTier() {
        let s = ModelSelection(models: [model("a", .vocals, [.max]), model("b", .vocals, [.fast, .balanced])])
        #expect(s.model(for: .vocals, tier: .balanced)?.id == "b")
        #expect(s.model(for: .vocals, tier: .max)?.id == "a")
        #expect(s.model(for: .band6, tier: .max) == nil)
    }

    @Test func tierFallsBackToAnOfferedOneForTheMode() {
        let s = ModelSelection(models: [model("v", .vocals, [.balanced]),
                                        model("f", .band4, [.fast]), model("m", .band4, [.max])])
        #expect(s.tier(for: .band4, preferring: .max) == .max)
        // "balanced" is not offered for 4 stems: pick the best quality on offer.
        #expect(s.tier(for: .band4, preferring: .balanced) == .max)
        #expect(s.tier(for: .vocals, preferring: .fast) == .balanced)
        #expect(s.tier(for: .band6, preferring: .balanced) == nil)
    }

    @Test func defaultTierIsTheHighestQualityOnOffer() {
        let s = ModelSelection(models: [model("zf", .vocals, [.balanced]), model("sw", .vocals, [.max]),
                                        model("f", .band4, [.fast])])
        #expect(s.defaultTier(for: .vocals) == .max)
        #expect(s.defaultTier(for: .band4) == .fast)
        #expect(s.defaultTier(for: .band6) == nil)
    }

    @Test func studioIsSelectableWithoutChangingDefaultsOrFallbacks() throws {
        let studio = try #require(QualityTier(rawValue: "studio"))
        for (mode, standard) in [(SeparationMode.vocals, QualityTier.max), (.band4, .max), (.band6, .balanced)] {
            let s = ModelSelection(models: [model("studio", mode, [studio]), model("base", mode, [standard])])
            #expect(s.availableTiers(for: mode) == [standard, studio])
            #expect(s.model(for: mode, tier: studio)?.id == "studio")
            #expect(s.defaultTier(for: mode) == standard)
            #expect(s.tier(for: mode, preferring: .fast) == standard)
            #expect(s.tier(for: mode, preferring: studio) == studio)
        }
    }

    @Test func unavailableStudioNoticeOnlyAppliesToTheSelectedMode() {
        var studio = model("studio", .vocals, [.studio])
        var band = model("band", .band6, [.balanced])
        studio.isAvailable = false
        band.isAvailable = false
        let selection = ModelSelection(models: [studio, band])
        #expect(selection.unavailableModels(for: .vocals) == [studio, band])
        #expect(selection.unavailableModels(for: .band4) == [band])
    }
}
