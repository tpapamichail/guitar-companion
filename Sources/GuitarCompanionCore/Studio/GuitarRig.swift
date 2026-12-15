@preconcurrency import AVFoundation
import CoreAudio
import Foundation

public enum RigError: Error, LocalizedError {
    case noInput
    case pluginUnavailable

    public var errorDescription: String? {
        switch self {
        case .noInput: "No audio input is available."
        case .pluginUnavailable: "The Audio Unit could not be loaded."
        }
    }
}

/// An installed Audio Unit effect the rig can host.
public struct PluginInfo: Hashable, Sendable, Identifiable {
    public var name: String
    public var manufacturer: String
    public var reference: PluginReference
    public var id: PluginReference { reference }
}

/// Live guitar input: input → gain + tone (EQ) → drive → delay → reverb
/// → optional Audio Unit → monitor.
///
/// It runs on its own `AVAudioEngine`, separate from the song player: on
/// macOS an engine's input and output share one device unit, and the player
/// must keep working when there is no input. Both engines are clocked by host
/// time, which is how recordings are aligned to the song.
@MainActor
public final class GuitarRig {
    public var settings = RigSettings() { didSet { apply() } }
    /// Processed guitar (stereo), with the host time of its first sample. Called on an audio thread.
    public var onCapture: (@Sendable (AVAudioPCMBuffer, AVAudioTime) -> Void)? {
        get { sink.capture }
        set { sink.capture = newValue }
    }
    /// Guitar before drive and ambience, mono, for the tuner. Called on an audio thread.
    public var onDryInput: (@Sendable ([Float]) -> Void)? {
        get { sink.dry }
        set { sink.dry = newValue }
    }
    public private(set) var plugin: AVAudioUnit?
    public var isRunning: Bool { engine.isRunning }
    public var sampleRate: Double { format.sampleRate }

    private let engine = AVAudioEngine()
    private let inputMixer = AVAudioMixerNode()
    private let tone = AVAudioUnitEQ(numberOfBands: 3)
    private let drive = AVAudioUnitDistortion()
    private let delay = AVAudioUnitDelay()
    private let reverb = AVAudioUnitReverb()
    private let fxOut = AVAudioMixerNode()
    private let monitor = AVAudioMixerNode()
    private let offlineSource: OfflineSource?
    private let sink = Sink()
    private var format: AVAudioFormat

    /// - Parameters:
    ///   - offlineInput: test hook; when set the engine renders offline and
    ///     pulls mono input samples from it instead of a device.
    public init(offlineInput: (@Sendable (Int) -> [Float])? = nil, sampleRate: Double = 48_000) throws {
        let mono: AVAudioFormat
        if let offlineInput {
            format = AVAudioFormat(standardFormatWithSampleRate: sampleRate, channels: 2)!
            mono = AVAudioFormat(standardFormatWithSampleRate: sampleRate, channels: 1)!
            let source = OfflineSource(format: mono, maximumFrames: 4096, pull: offlineInput)
            offlineSource = source
            try engine.enableManualRenderingMode(.offline, format: format, maximumFrameCount: 4096)
            guard engine.inputNode.setManualRenderingInputPCMFormat(mono, inputBlock: { source.provide($0) }) else {
                throw RigError.noInput
            }
        } else {
            offlineSource = nil
            let hardware = engine.inputNode.inputFormat(forBus: 0)
            guard hardware.channelCount > 0, hardware.sampleRate > 0 else { throw RigError.noInput }
            format = AVAudioFormat(standardFormatWithSampleRate: hardware.sampleRate, channels: 2)!
            mono = AVAudioFormat(standardFormatWithSampleRate: hardware.sampleRate, channels: 1)!
        }
        for node in [inputMixer, tone, drive, delay, reverb, fxOut, monitor] as [AVAudioNode] { engine.attach(node) }
        engine.connect(engine.inputNode, to: inputMixer, format: mono)
        connectChain()
        engine.connect(fxOut, to: monitor, format: format)
        engine.connect(monitor, to: engine.mainMixerNode, format: format)

        tone.bands[0].filterType = .lowShelf
        tone.bands[0].frequency = 100
        tone.bands[1].filterType = .parametric
        tone.bands[1].frequency = 800
        tone.bands[1].bandwidth = 1.5
        tone.bands[2].filterType = .highShelf
        tone.bands[2].frequency = 3_200
        drive.loadFactoryPreset(.multiDistortedCubed)
        delay.lowPassCutoff = 6_000
        reverb.loadFactoryPreset(.mediumRoom)
        installTaps()
        apply()
    }

    // MARK: - Running

    /// Starts realtime monitoring on the selected device.
    public func start() throws {
        guard offlineSource == nil, !isRunning else { return }
        engine.stop()
        configureDevice()
        engine.prepare()
        try engine.start()
    }

    public func stop() {
        engine.stop()
    }

    /// Estimated monitoring delay in seconds (input + output + both buffers).
    public var monitoringLatency: Double {
        guard offlineSource == nil else { return 0 }
        let buffer = Double(currentBufferFrames) / format.sampleRate
        return engine.inputNode.presentationLatency + engine.outputNode.presentationLatency + 2 * buffer
            + (plugin.map { $0.latency } ?? 0)
    }

    /// Seconds between a sound reaching the input and its capture timestamp.
    public var inputLatency: Double {
        offlineSource == nil ? engine.inputNode.presentationLatency : 0
    }

    // MARK: - Plugins

    public static func availablePlugins() -> [PluginInfo] {
        var result: [PluginInfo] = []
        for type in [kAudioUnitType_Effect, kAudioUnitType_MusicEffect] {
            let query = AudioComponentDescription(componentType: type, componentSubType: 0, componentManufacturer: 0,
                                                  componentFlags: 0, componentFlagsMask: 0)
            for component in AVAudioUnitComponentManager.shared().components(matching: query) {
                result.append(PluginInfo(name: component.name, manufacturer: component.manufacturerName,
                                         reference: PluginReference(component.audioComponentDescription)))
            }
        }
        return result.sorted { ($0.manufacturer, $0.name) < ($1.manufacturer, $1.name) }
    }

    /// Inserts an Audio Unit after the built-in effects (nil removes it).
    public func loadPlugin(_ reference: PluginReference?) async throws {
        var unit: AVAudioUnit?
        if let reference {
            do {
                unit = try await AVAudioUnit.instantiate(with: reference.description,
                                                         options: offlineSource == nil ? .loadOutOfProcess : [])
            } catch {
                throw RigError.pluginUnavailable
            }
        }
        // A take can end while the Audio Unit is being instantiated.
        let wasRunning = isRunning
        engine.stop()
        if let plugin { engine.detach(plugin) }
        plugin = unit
        if let unit { engine.attach(unit) }
        connectChain()
        settings.plugin = reference
        if wasRunning || offlineSource != nil { try engine.start() }
    }

    // MARK: - Internals

    private func connectChain() {
        engine.disconnectNodeOutput(inputMixer)
        engine.disconnectNodeOutput(reverb)
        engine.connect(inputMixer, to: tone, format: format)
        engine.connect(tone, to: drive, format: format)
        engine.connect(drive, to: delay, format: format)
        engine.connect(delay, to: reverb, format: format)
        if let plugin {
            engine.disconnectNodeOutput(plugin)
            engine.connect(reverb, to: plugin, format: format)
            engine.connect(plugin, to: fxOut, format: format)
        } else {
            engine.connect(reverb, to: fxOut, format: format)
        }
    }

    private func installTaps() {
        let sink = self.sink
        tone.installTap(onBus: 0, bufferSize: 1024, format: nil) { @Sendable buffer, _ in
            guard let dry = sink.dry, let data = buffer.floatChannelData else { return }
            dry(Array(UnsafeBufferPointer(start: data[0], count: Int(buffer.frameLength))))
        }
        fxOut.installTap(onBus: 0, bufferSize: 1024, format: nil) { @Sendable buffer, time in
            sink.capture?(buffer, time)
        }
    }

    private func apply() {
        let s = settings.clamped
        tone.globalGain = s.inputGainDB
        tone.bands[0].gain = s.bass
        tone.bands[1].gain = s.mid
        tone.bands[2].gain = s.treble
        for band in tone.bands { band.bypass = false }
        drive.bypass = s.drive <= 0
        drive.preGain = -12 + 24 * s.drive
        drive.wetDryMix = 100 * min(1, 0.4 + s.drive)
        delay.bypass = s.delayMix <= 0
        delay.wetDryMix = 100 * s.delayMix
        delay.delayTime = s.delayTime
        delay.feedback = 100 * s.delayFeedback
        reverb.bypass = s.reverbMix <= 0
        reverb.wetDryMix = 100 * s.reverbMix
        monitor.outputVolume = s.monitoring ? s.outputVolume : 0
        if isRunning { applyBufferSize(s.bufferFrames) }
    }

    // MARK: Device

    private var ioUnit: AudioUnit? { engine.inputNode.audioUnit }

    private var currentBufferFrames: UInt32 {
        var frames: UInt32 = 0
        var size = UInt32(MemoryLayout<UInt32>.size)
        guard let ioUnit else { return 0 }
        AudioUnitGetProperty(ioUnit, kAudioDevicePropertyBufferFrameSize, kAudioUnitScope_Global, 0, &frames, &size)
        return frames
    }

    private func configureDevice() {
        guard let ioUnit else { return }
        let s = settings.clamped
        if let uid = s.inputDeviceUID, let device = AudioDevices.device(uid: uid) {
            var id = device.id
            AudioUnitSetProperty(ioUnit, kAudioOutputUnitProperty_CurrentDevice, kAudioUnitScope_Global, 0,
                                 &id, UInt32(MemoryLayout<AudioDeviceID>.size))
        }
        // Route the chosen device channel to the rig's single input channel.
        let available = Int(engine.inputNode.inputFormat(forBus: 0).channelCount)
        var map: [Int32] = [Int32(min(s.inputChannel, max(0, available - 1)))]
        AudioUnitSetProperty(ioUnit, kAudioOutputUnitProperty_ChannelMap, kAudioUnitScope_Output, 1,
                             &map, UInt32(MemoryLayout<Int32>.size * map.count))
        applyBufferSize(s.bufferFrames)
    }

    private func applyBufferSize(_ frames: Int) {
        guard offlineSource == nil, let ioUnit else { return }
        var value = UInt32(frames)
        AudioUnitSetProperty(ioUnit, kAudioDevicePropertyBufferFrameSize, kAudioUnitScope_Global, 0,
                             &value, UInt32(MemoryLayout<UInt32>.size))
    }

    /// Offline rendering for tests.
    func renderOffline(seconds: Double) throws -> AVAudioPCMBuffer {
        precondition(offlineSource != nil, "renderOffline requires an offline input")
        if !engine.isRunning { try engine.start() }
        let total = AVAudioFrameCount(seconds * format.sampleRate)
        let output = AVAudioPCMBuffer(pcmFormat: engine.manualRenderingFormat, frameCapacity: total)!
        let chunk = AVAudioPCMBuffer(pcmFormat: engine.manualRenderingFormat, frameCapacity: 1024)!
        while output.frameLength < total {
            let frames = min(chunk.frameCapacity, total - output.frameLength)
            guard try engine.renderOffline(frames, to: chunk) == .success else { break }
            for ch in 0..<Int(output.format.channelCount) {
                output.floatChannelData![ch].advanced(by: Int(output.frameLength))
                    .update(from: chunk.floatChannelData![ch], count: Int(chunk.frameLength))
            }
            output.frameLength += chunk.frameLength
        }
        return output
    }
}

/// Callbacks shared with the audio threads.
private final class Sink: @unchecked Sendable {
    private let lock = NSLock()
    private var _capture: (@Sendable (AVAudioPCMBuffer, AVAudioTime) -> Void)?
    private var _dry: (@Sendable ([Float]) -> Void)?
    var capture: (@Sendable (AVAudioPCMBuffer, AVAudioTime) -> Void)? {
        get { lock.withLock { _capture } }
        set { lock.withLock { _capture = newValue } }
    }
    var dry: (@Sendable ([Float]) -> Void)? {
        get { lock.withLock { _dry } }
        set { lock.withLock { _dry = newValue } }
    }
}

/// Feeds offline input; the buffer outlives each render call.
private final class OfflineSource: @unchecked Sendable {
    private let buffer: AVAudioPCMBuffer
    private let pull: @Sendable (Int) -> [Float]

    init(format: AVAudioFormat, maximumFrames: AVAudioFrameCount, pull: @escaping @Sendable (Int) -> [Float]) {
        buffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: maximumFrames)!
        self.pull = pull
    }

    func provide(_ frames: AVAudioFrameCount) -> UnsafePointer<AudioBufferList>? {
        let count = Int(min(frames, buffer.frameCapacity))
        let samples = pull(count)
        buffer.frameLength = AVAudioFrameCount(count)
        let out = buffer.floatChannelData![0]
        for i in 0..<count { out[i] = i < samples.count ? samples[i] : 0 }
        return UnsafePointer(buffer.audioBufferList)
    }
}
