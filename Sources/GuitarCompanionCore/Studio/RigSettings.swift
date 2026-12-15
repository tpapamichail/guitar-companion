@preconcurrency import AVFoundation
import Foundation

/// Identifies an installed Audio Unit effect.
public struct PluginReference: Codable, Hashable, Sendable {
    public var type: UInt32
    public var subtype: UInt32
    public var manufacturer: UInt32

    public init(_ description: AudioComponentDescription) {
        type = description.componentType
        subtype = description.componentSubType
        manufacturer = description.componentManufacturer
    }

    public var description: AudioComponentDescription {
        AudioComponentDescription(componentType: type, componentSubType: subtype,
                                  componentManufacturer: manufacturer, componentFlags: 0, componentFlagsMask: 0)
    }
}

/// Guitar input and effect settings. Persisted per user, not per song.
public struct RigSettings: Codable, Hashable, Sendable {
    public enum Preset: String, CaseIterable, Codable, Sendable { case clean, crunch, lead }

    public static let gainRange: ClosedRange<Float> = -24...24
    public static let toneRange: ClosedRange<Float> = -12...12
    public static let delayTimeRange: ClosedRange<Double> = 0.05...1.5

    /// Input gain in dB, before the effects.
    public var inputGainDB: Float = 0
    /// Tone controls in dB.
    public var bass: Float = 0
    public var mid: Float = 0
    public var treble: Float = 0
    /// Distortion amount 0…1 (0 bypasses it).
    public var drive: Float = 0
    /// Delay wet mix 0…1 (0 bypasses it), time in seconds, feedback 0…0.9.
    public var delayMix: Float = 0
    public var delayTime: Double = 0.35
    public var delayFeedback: Float = 0.3
    /// Reverb wet mix 0…1 (0 bypasses it).
    public var reverbMix: Float = 0
    /// Monitoring volume 0…1.
    public var outputVolume: Float = 0.8
    /// Hear the processed guitar. Recording works either way.
    public var monitoring = true
    /// Extra recording offset in milliseconds, added to the measured latency.
    public var latencyNudgeMS: Double = 0
    /// Device input channel (0-based) used as the guitar input.
    public var inputChannel = 0
    /// Core Audio UID of the input device (nil = system default).
    public var inputDeviceUID: String?
    /// Preferred I/O buffer size in frames (smaller = lower latency).
    public var bufferFrames = 128
    /// Optional third-party Audio Unit inserted after the built-in effects.
    public var plugin: PluginReference?

    public init() {}

    public static func preset(_ preset: Preset) -> RigSettings {
        var s = RigSettings()
        switch preset {
        case .clean:
            s.mid = 1; s.treble = 2; s.reverbMix = 0.15
        case .crunch:
            s.drive = 0.45; s.bass = 1; s.mid = 3; s.reverbMix = 0.12
        case .lead:
            s.drive = 0.8; s.mid = 4; s.treble = 1; s.delayMix = 0.25; s.delayTime = 0.38
            s.delayFeedback = 0.35; s.reverbMix = 0.2
        }
        return s
    }

    /// Change the tone without changing interface, plug-in or monitoring volume.
    public func applyingTone(_ preset: Preset) -> Self {
        var result = Self.preset(preset)
        result.inputDeviceUID = inputDeviceUID
        result.inputChannel = inputChannel
        result.bufferFrames = bufferFrames
        result.latencyNudgeMS = latencyNudgeMS
        result.monitoring = monitoring
        result.outputVolume = outputVolume
        result.plugin = plugin
        return result
    }

    public var activeTone: Preset? { Preset.allCases.first { applyingTone($0) == self } }

    /// Every value limited to its valid range.
    public var clamped: RigSettings {
        var s = self
        s.inputGainDB = s.inputGainDB.clamped(to: Self.gainRange)
        s.bass = s.bass.clamped(to: Self.toneRange)
        s.mid = s.mid.clamped(to: Self.toneRange)
        s.treble = s.treble.clamped(to: Self.toneRange)
        s.drive = s.drive.clamped(to: 0...1)
        s.delayMix = s.delayMix.clamped(to: 0...1)
        s.delayTime = s.delayTime.clamped(to: Self.delayTimeRange)
        s.delayFeedback = s.delayFeedback.clamped(to: 0...0.9)
        s.reverbMix = s.reverbMix.clamped(to: 0...1)
        s.outputVolume = s.outputVolume.clamped(to: 0...1)
        s.latencyNudgeMS = s.latencyNudgeMS.clamped(to: -200...200)
        s.inputChannel = max(0, s.inputChannel)
        s.bufferFrames = s.bufferFrames.clamped(to: 32...2048)
        return s
    }

    public init(from decoder: Decoder) throws {
        let c = try decoder.container(keyedBy: CodingKeys.self)
        let d = RigSettings()
        inputGainDB = try c.decodeIfPresent(Float.self, forKey: .inputGainDB) ?? d.inputGainDB
        bass = try c.decodeIfPresent(Float.self, forKey: .bass) ?? d.bass
        mid = try c.decodeIfPresent(Float.self, forKey: .mid) ?? d.mid
        treble = try c.decodeIfPresent(Float.self, forKey: .treble) ?? d.treble
        drive = try c.decodeIfPresent(Float.self, forKey: .drive) ?? d.drive
        delayMix = try c.decodeIfPresent(Float.self, forKey: .delayMix) ?? d.delayMix
        delayTime = try c.decodeIfPresent(Double.self, forKey: .delayTime) ?? d.delayTime
        delayFeedback = try c.decodeIfPresent(Float.self, forKey: .delayFeedback) ?? d.delayFeedback
        reverbMix = try c.decodeIfPresent(Float.self, forKey: .reverbMix) ?? d.reverbMix
        outputVolume = try c.decodeIfPresent(Float.self, forKey: .outputVolume) ?? d.outputVolume
        monitoring = try c.decodeIfPresent(Bool.self, forKey: .monitoring) ?? d.monitoring
        latencyNudgeMS = try c.decodeIfPresent(Double.self, forKey: .latencyNudgeMS) ?? d.latencyNudgeMS
        inputChannel = try c.decodeIfPresent(Int.self, forKey: .inputChannel) ?? d.inputChannel
        inputDeviceUID = try c.decodeIfPresent(String.self, forKey: .inputDeviceUID)
        bufferFrames = try c.decodeIfPresent(Int.self, forKey: .bufferFrames) ?? d.bufferFrames
        plugin = try c.decodeIfPresent(PluginReference.self, forKey: .plugin)
    }
}

extension Comparable {
    func clamped(to range: ClosedRange<Self>) -> Self { min(max(self, range.lowerBound), range.upperBound) }
}
