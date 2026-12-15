import AVFoundation
import Foundation
import Testing
@testable import GuitarCompanionCore

struct StudioExperienceTests {
    @Test func meterReadsBothChannelsAndAppliesFader() throws {
        let format = try #require(AVAudioFormat(standardFormatWithSampleRate: 44100, channels: 2))
        let buffer = try #require(AVAudioPCMBuffer(pcmFormat: format, frameCapacity: 32))
        buffer.frameLength = 32
        let channels = try #require(buffer.floatChannelData)
        for i in 0..<32 { channels[0][i] = 0.1; channels[1][i] = -0.5 }
        let meter = StemMeter()
        #expect(meter.level(gain: 1) == 0)
        meter.measure(buffer)
        #expect(abs(meter.level(gain: 1) - 0.9) < 0.001)
        #expect(meter.level(gain: 0) == 0)
        #expect(meter.level(gain: 2) == 1)
        #expect(meter.level(gain: 0.001) == 0)
        buffer.frameLength = 0
        meter.measure(buffer)
        #expect(meter.level(gain: 1) == 0)
    }

    @Test func presetTracksEditsAndKeepsInputAndListeningLevel() {
        var rig = RigSettings()
        rig.inputDeviceUID = "USB"
        rig.inputChannel = 2
        rig.bufferFrames = 256
        rig.latencyNudgeMS = 12
        rig.monitoring = false
        rig.outputVolume = 0.24
        for preset in RigSettings.Preset.allCases {
            var changed = rig.applyingTone(preset)
            #expect(changed.activeTone == preset)
            #expect(changed.inputDeviceUID == "USB" && changed.inputChannel == 2 && changed.bufferFrames == 256)
            #expect(changed.latencyNudgeMS == 12 && !changed.monitoring && changed.outputVolume == 0.24)
            changed.treble = -10
            #expect(changed.activeTone == nil)
        }
    }

    @Test func shortSessionsNeverShowZeroMinutes() {
        #expect(PracticeDuration(seconds: 0) == .minutes(0))
        #expect(PracticeDuration(seconds: 11.6) == .seconds(12))
        #expect(PracticeDuration(seconds: 59.9) == .minutes(1))
        #expect(PracticeDuration(seconds: 112) == .minutes(2))
        #expect(PracticeDuration(seconds: 3660) == .hours(1, minutes: 1))
    }

    @Test func libraryShowsStemCountAndDuration() {
        var song = sampleSong()
        #expect(song.stemSummary.isEmpty)
        song.stems = [.vocals: "v.wav", .instrumental: "i.wav"]
        #expect(song.stemSummary == [.vocals, .instrumental])
        #expect(TimeFormatting.clock(song.durationSeconds) == "0:03")
    }
}

extension StudioExperienceTests {
    @Test func guitarIsFirstInTheMixerWithoutChangingExportOrder() {
        let mixer = MixerState(stems: [.drums, .guitar, .vocals, .bass])
        #expect(mixer.practiceOrder == [.guitar, .vocals, .drums, .bass])
        #expect(mixer.stems == [.vocals, .drums, .bass, .guitar])
        let two = MixerState(stems: [.vocals, .instrumental])
        #expect(two.practiceOrder == two.stems)
    }
}
