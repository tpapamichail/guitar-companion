@preconcurrency import AVFoundation
import Foundation
import Testing
@testable import GuitarCompanionCore

/// Thread-safe accumulator for audio-thread callbacks.
private final class Box<T>: @unchecked Sendable {
    private let lock = NSLock()
    private var _value: T
    init(_ value: T) { _value = value }
    var value: T { lock.withLock { _value } }
    func update(_ change: (inout T) -> Void) { lock.withLock { change(&_value) } }
}

/// Mono test signal pulled by the rig's offline input.
private final class Signal: @unchecked Sendable {
    let sampleRate: Double
    private let generator: (Int) -> Float
    private(set) var position = 0
    init(sampleRate: Double = 48_000, _ generator: @escaping (Int) -> Float) {
        self.sampleRate = sampleRate
        self.generator = generator
    }
    func next(_ count: Int) -> [Float] {
        defer { position += count }
        return (0..<count).map { generator(position + $0) }
    }
    static func sine(_ frequency: Double, amplitude: Float = 0.5, sampleRate: Double = 48_000) -> Signal {
        Signal(sampleRate: sampleRate) { amplitude * Float(sin(2 * .pi * frequency * Double($0) / sampleRate)) }
    }
}

private func peak(_ b: AVAudioPCMBuffer, from start: Int = 0, to end: Int? = nil) -> Float {
    let x = b.floatChannelData![0]
    return (start..<(end ?? Int(b.frameLength))).reduce(0) { max($0, abs(x[$1])) }
}

/// Magnitude of `frequency` in channel 0 (Goertzel, over the second half to skip start-up).
private func magnitude(_ b: AVAudioPCMBuffer, at frequency: Double) -> Double {
    let x = b.floatChannelData![0], n = Int(b.frameLength), start = n / 2
    let w = 2 * Double.pi * frequency / b.format.sampleRate
    var s1 = 0.0, s2 = 0.0
    for i in start..<n {
        let s = Double(x[i]) + 2 * cos(w) * s1 - s2
        s2 = s1; s1 = s
    }
    return (s1 * s1 + s2 * s2 - 2 * cos(w) * s1 * s2).squareRoot() / Double(n - start)
}

/// Power outside the fundamental relative to the fundamental (THD+N), second half.
private func distortion(_ b: AVAudioPCMBuffer, fundamental: Double) -> Double {
    let x = b.floatChannelData![0], n = Int(b.frameLength)
    var total = 0.0
    for i in (n / 2)..<n { total += Double(x[i] * x[i]) }
    total /= Double(n - n / 2)
    let amplitude = 2 * magnitude(b, at: fundamental)
    let fundamentalPower = amplitude * amplitude / 2
    return (max(0, total - fundamentalPower) / fundamentalPower).squareRoot()
}

@MainActor
private func render(_ settings: RigSettings, _ signal: Signal, seconds: Double = 1,
                    configure: (GuitarRig) async throws -> Void = { _ in }) async throws -> AVAudioPCMBuffer {
    let rig = try GuitarRig(offlineInput: signal.next, sampleRate: signal.sampleRate)
    rig.settings = settings
    try await configure(rig)
    return try rig.renderOffline(seconds: seconds)
}

private var flat: RigSettings {
    var s = RigSettings()
    s.outputVolume = 1
    return s
}

@MainActor
@Suite struct GuitarRigTests {
    @Test func flatSettingsPassTheSignalAtUnityGain() async throws {
        let out = try await render(flat, .sine(220))
        #expect(abs(peak(out, from: 24_000) - 0.5) < 0.03)
    }

    @Test func inputGainScalesTheSignal() async throws {
        var s = flat
        s.inputGainDB = 6
        let out = try await render(s, .sine(220, amplitude: 0.25))
        #expect(abs(peak(out, from: 24_000) - 0.25 * 1.995) < 0.03)
    }

    @Test func monitoringOffSilencesOutputButStillCaptures() async throws {
        var s = flat
        s.monitoring = false
        let captured = Box<Float>(0), frames = Box(0)
        let out = try await render(s, .sine(220)) { rig in
            rig.onCapture = { buffer, _ in
                frames.update { $0 += Int(buffer.frameLength) }
                captured.update { $0 = max($0, peak(buffer)) }
            }
        }
        #expect(peak(out) < 1e-4)
        #expect(frames.value >= 40_000)
        #expect(captured.value > 0.4)
    }

    @Test func dryInputFeedsTheTunerRegardlessOfEffects() async throws {
        var s = flat
        s.drive = 1
        s.reverbMix = 1
        let collected = Box<[Float]>([])
        _ = try await render(s, .sine(110)) { rig in
            rig.onDryInput = { samples in collected.update { $0 += samples } }
        }
        #expect(collected.value.count >= 40_000)
        let pitch = PitchDetector.detect(Array(collected.value.suffix(4_096)), sampleRate: 48_000)
        #expect(abs((pitch?.frequency ?? 0) - 110) < 0.5)
    }

    @Test func driveAddsHarmonics() async throws {
        let clean = try await render(flat, .sine(220))
        var s = flat
        s.drive = 0.8
        let driven = try await render(s, .sine(220))
        #expect(distortion(clean, fundamental: 220) < 0.01)
        #expect(distortion(driven, fundamental: 220) > 0.1)
    }

    @Test func trebleCutAttenuatesHighsOnly() async throws {
        var s = flat
        s.treble = -12
        let highFlat = magnitude(try await render(flat, .sine(6_000, amplitude: 0.2)), at: 6_000)
        let highCut = magnitude(try await render(s, .sine(6_000, amplitude: 0.2)), at: 6_000)
        let lowFlat = magnitude(try await render(flat, .sine(150, amplitude: 0.2)), at: 150)
        let lowCut = magnitude(try await render(s, .sine(150, amplitude: 0.2)), at: 150)
        #expect(20 * log10(highCut / highFlat) < -8)
        #expect(abs(20 * log10(lowCut / lowFlat)) < 1)
    }

    @Test func delayRepeatsTheInput() async throws {
        // A 20 ms burst at 0.1 s; with a 250 ms delay an echo appears near 0.35 s.
        let burst = Signal { i in (4_800..<5_760).contains(i) ? 0.5 * Float(sin(2 * .pi * 440 * Double(i) / 48_000)) : 0 }
        var s = flat
        s.delayMix = 0.5
        s.delayTime = 0.25
        s.delayFeedback = 0
        let out = try await render(s, burst, seconds: 0.6)
        #expect(peak(out, from: 16_800, to: 17_800) > 0.1)
        let dry = try await render(flat, Signal { i in (4_800..<5_760).contains(i) ? 0.5 * Float(sin(2 * .pi * 440 * Double(i) / 48_000)) : 0 }, seconds: 0.6)
        #expect(peak(dry, from: 16_800, to: 17_800) < 0.01)
    }

    @Test func insertsAnAudioUnitPlugin() async throws {
        let lowpass = AudioComponentDescription(componentType: kAudioUnitType_Effect,
                                                componentSubType: kAudioUnitSubType_LowPassFilter,
                                                componentManufacturer: kAudioUnitManufacturer_Apple,
                                                componentFlags: 0, componentFlagsMask: 0)
        #expect(GuitarRig.availablePlugins().contains { $0.reference == PluginReference(lowpass) })
        let plain = magnitude(try await render(flat, .sine(8_000, amplitude: 0.2)), at: 8_000)
        let filtered = magnitude(try await render(flat, .sine(8_000, amplitude: 0.2)) { rig in
            try await rig.loadPlugin(PluginReference(lowpass))
            let au = try #require(rig.plugin?.auAudioUnit)
            au.parameterTree?.allParameters.first { $0.address == AUParameterAddress(kLowPassParam_CutoffFrequency) }?.value = 500
        }, at: 8_000)
        #expect(20 * log10(filtered / plain) < -20)
    }
}

@Suite struct RigSettingsTests {
    @Test func presetsDiffer() {
        #expect(RigSettings.preset(.clean).drive == 0)
        #expect(RigSettings.preset(.crunch).drive > 0)
        #expect(RigSettings.preset(.lead).drive > RigSettings.preset(.crunch).drive)
        #expect(RigSettings.preset(.lead).delayMix > 0)
    }

    @Test func decodesOlderDocuments() throws {
        let s = try JSONDecoder().decode(RigSettings.self, from: Data(#"{"drive":0.4}"#.utf8))
        #expect(s.drive == 0.4)
        #expect(s.monitoring == RigSettings().monitoring)
        let round = try JSONDecoder().decode(RigSettings.self, from: JSONEncoder().encode(RigSettings.preset(.lead)))
        #expect(round == .preset(.lead))
    }

    @Test func clampsValues() {
        var s = RigSettings()
        s.drive = 3
        s.inputGainDB = 100
        s.treble = -40
        let c = s.clamped
        #expect(c.drive == 1)
        #expect(c.inputGainDB == RigSettings.gainRange.upperBound)
        #expect(c.treble == RigSettings.toneRange.lowerBound)
    }
}
