import Testing
@testable import GuitarCompanionCore

@Suite struct PracticePresetTests {
    let six: [StemKind] = [.vocals, .drums, .bass, .guitar, .piano, .other]
    let two: [StemKind] = [.vocals, .instrumental]

    func audible(_ mixer: MixerState) -> Set<StemKind> {
        Set(mixer.stems.filter { mixer.effectiveGain(for: $0) > 0 })
    }

    @Test func guitarPracticeRemovesOnlyTheGuitar() {
        let mixer = PracticePreset.guitarPractice.apply(to: MixerState(stems: six))
        #expect(audible(mixer) == [.vocals, .drums, .bass, .piano, .other])
    }

    @Test func rhythmSectionKeepsDrumsAndBass() {
        #expect(audible(PracticePreset.rhythmSection.apply(to: MixerState(stems: six))) == [.drums, .bass])
    }

    @Test func guitarSoloKeepsOnlyGuitar() {
        #expect(audible(PracticePreset.guitarSolo.apply(to: MixerState(stems: six))) == [.guitar])
    }

    @Test func vocalsOnlyAndOriginalMix() {
        var muted = MixerState(stems: six)
        muted[.drums].isMuted = true
        muted[.bass].isSoloed = true
        #expect(audible(PracticePreset.vocalsOnly.apply(to: muted)) == [.vocals])
        #expect(audible(PracticePreset.originalMix.apply(to: muted)) == Set(six))
    }

    @Test func presetsKeepTheUsersVolumesAndPans() {
        var mixer = MixerState(stems: six)
        mixer[.vocals].volume = 0.4
        mixer[.vocals].pan = -0.3
        let applied = PracticePreset.guitarPractice.apply(to: mixer)
        #expect(applied[.vocals].volume == 0.4)
        #expect(applied[.vocals].pan == -0.3)
    }

    @Test func availabilityDependsOnTheStems() {
        #expect(PracticePreset.allCases.allSatisfy { $0.missingStems(in: six).isEmpty })
        #expect(PracticePreset.originalMix.missingStems(in: two).isEmpty)
        #expect(PracticePreset.vocalsOnly.missingStems(in: two).isEmpty)
        #expect(PracticePreset.guitarPractice.missingStems(in: two) == [.guitar])
        #expect(PracticePreset.rhythmSection.missingStems(in: two) == [.drums, .bass])
        #expect(PracticePreset.guitarSolo.missingStems(in: two) == [.guitar])
    }

    @Test func recognisesWhichPresetTheMixerMatches() {
        let mixer = MixerState(stems: six)
        #expect(PracticePreset.matching(mixer) == .originalMix)
        #expect(PracticePreset.matching(PracticePreset.guitarPractice.apply(to: mixer)) == .guitarPractice)
        var custom = mixer
        custom[.piano].isMuted = true
        #expect(PracticePreset.matching(custom) == nil)  // a custom mix
    }
}
