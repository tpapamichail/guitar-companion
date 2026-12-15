import Foundation
import Testing
@testable import GuitarCompanionCore

@Suite struct MixerStateTests {
    let stems: [StemKind] = [.vocals, .instrumental]

    @Test func defaultGainIsUnityForEveryStem() {
        let mixer = MixerState(stems: stems)
        #expect(mixer.effectiveGain(for: .vocals) == 1)
        #expect(mixer.effectiveGain(for: .instrumental) == 1)
    }

    @Test func volumeScalesGain() {
        var mixer = MixerState(stems: stems)
        mixer[.vocals].volume = 0.25
        #expect(mixer.effectiveGain(for: .vocals) == 0.25)
    }

    @Test func mutedStemIsSilent() {
        var mixer = MixerState(stems: stems)
        mixer[.vocals].isMuted = true
        #expect(mixer.effectiveGain(for: .vocals) == 0)
        #expect(mixer.effectiveGain(for: .instrumental) == 1)
    }

    @Test func soloSilencesNonSoloedStems() {
        var mixer = MixerState(stems: stems)
        mixer[.vocals].isSoloed = true
        #expect(mixer.effectiveGain(for: .vocals) == 1)
        #expect(mixer.effectiveGain(for: .instrumental) == 0)
    }

    @Test func muteWinsOverSolo() {
        var mixer = MixerState(stems: stems)
        mixer[.vocals].isSoloed = true
        mixer[.vocals].isMuted = true
        #expect(mixer.effectiveGain(for: .vocals) == 0)
    }

    @Test func volumeIsClampedToSafeRange() {
        var mixer = MixerState(stems: stems)
        mixer[.vocals].volume = 7
        #expect(mixer.effectiveGain(for: .vocals) == MixerState.maxVolume)
        mixer[.vocals].volume = -1
        #expect(mixer.effectiveGain(for: .vocals) == 0)
    }

    @Test func roundTripsThroughJSON() throws {
        var mixer = MixerState(stems: stems)
        mixer[.vocals].volume = 0.5
        mixer[.instrumental].isMuted = true
        mixer.masterVolume = 0.8
        mixer.stabilizeBacking = true
        mixer.vocalLeveling = true
        let saved = SavedMix(name: "Backing", mixer: mixer)
        #expect(MixerState(stems: stems).applying(saved).vocalLeveling)
        #expect(MixerState(stems: stems).applying(saved).stabilizeBacking)
        #expect(ExportSelection.withoutVocals.mixer(from: mixer).stabilizeBacking)
        #expect(!ExportSelection.stem(.instrumental).mixer(from: mixer).stabilizeBacking)
        #expect(!ExportSelection.vocalsOnly.mixer(from: mixer).stabilizeBacking)
        let data = try JSONEncoder().encode(mixer)
        #expect(try JSONDecoder().decode(MixerState.self, from: data) == mixer)
    }

    @Test func vocalLevelingIsOffByDefaultAndRoundTrips() throws {
        var mixer = MixerState(stems: [.vocals, .instrumental])
        #expect(mixer.vocalLeveling == false)
        mixer.vocalLeveling = true
        let data = try JSONEncoder().encode(mixer)
        #expect(try JSONDecoder().decode(MixerState.self, from: data).vocalLeveling == true)
    }

    @Test func mixesSavedBeforeVocalLevelingStillDecode() throws {
        let old = #"{"masterVolume":1,"channels":{"vocals":{"volume":0.9,"isMuted":false,"pan":0,"isSoloed":true}}}"#
        let mixer = try JSONDecoder().decode(MixerState.self, from: Data(old.utf8))
        #expect(mixer.vocalLeveling == false)
        #expect(!mixer.stabilizeBacking)
        #expect(mixer[.vocals].volume == 0.9 && mixer[.vocals].isSoloed)
    }
}
