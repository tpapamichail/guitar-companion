@preconcurrency import AVFoundation
import Foundation

public enum PlayerError: Error, LocalizedError {
    case noStems
    case mismatchedStems(String)

    public var errorDescription: String? {
        switch self {
        case .noStems: "There are no stems to play."
        case .mismatchedStems(let detail): "Stems are not aligned: \(detail)"
        }
    }
}

/// Sample-accurate multitrack playback.
///
/// Graph: one `AVAudioPlayerNode` per stem → submix (master volume)
///        → peak limiter (clip protection) → main mixer → output.
///
/// Synchronisation rule: nodes are never paused or resumed individually.
/// Every transport change stops all nodes, schedules every stem from the same
/// frame and starts them together at one shared `AVAudioTime`.
@MainActor
public final class MultitrackPlayer {
    public private(set) var duration: TimeInterval = 0
    public private(set) var isPlaying = false
    public var onPlaybackFinished: (() -> Void)?

    private let engine = AVAudioEngine()
    private let submix = AVAudioMixerNode()
    private let limiter: AVAudioUnitEffect
    private let offline: Bool
    private var tracks: [StemKind: (node: AVAudioPlayerNode, file: AVAudioFile)] = [:]
    private var sampleRate: Double = 44_100
    private var length: AVAudioFramePosition = 0
    private var startFrame: AVAudioFramePosition = 0
    private var generation = 0
    private var mixer = MixerState(stems: [])

    public init(offlineRendering: Bool = false) throws {
        offline = offlineRendering
        limiter = AVAudioUnitEffect(audioComponentDescription: AudioComponentDescription(
            componentType: kAudioUnitType_Effect, componentSubType: kAudioUnitSubType_PeakLimiter,
            componentManufacturer: kAudioUnitManufacturer_Apple, componentFlags: 0, componentFlagsMask: 0))
        engine.attach(submix)
        engine.attach(limiter)
        if !offline {
            NotificationCenter.default.addObserver(forName: .AVAudioEngineConfigurationChange, object: engine,
                                                   queue: .main) { [weak self] _ in
                MainActor.assumeIsolated { self?.handleConfigurationChange() }
            }
        }
    }

    public var stems: [StemKind] { tracks.keys.sorted() }

    // MARK: - Loading

    public func load(stems urls: [StemKind: URL]) throws {
        guard !urls.isEmpty else { throw PlayerError.noStems }
        var files: [StemKind: AVAudioFile] = [:]
        for (kind, url) in urls { files[kind] = try AVAudioFile(forReading: url) }
        let reference = files.values.first!
        for (kind, file) in files {
            guard file.processingFormat.sampleRate == reference.processingFormat.sampleRate else {
                throw PlayerError.mismatchedStems("\(kind.rawValue) has a different sample rate")
            }
            guard file.length == reference.length else {
                throw PlayerError.mismatchedStems("\(kind.rawValue) has a different length")
            }
        }

        unload()
        sampleRate = reference.processingFormat.sampleRate
        length = reference.length
        duration = Double(length) / sampleRate

        let busFormat = AVAudioFormat(standardFormatWithSampleRate: sampleRate, channels: 2)!
        if offline {
            try engine.enableManualRenderingMode(.offline, format: busFormat, maximumFrameCount: 4096)
        }
        for (kind, file) in files {
            let node = AVAudioPlayerNode()
            engine.attach(node)
            engine.connect(node, to: submix, format: file.processingFormat)
            tracks[kind] = (node, file)
        }
        engine.connect(submix, to: limiter, format: busFormat)
        engine.connect(limiter, to: engine.mainMixerNode, format: busFormat)
        apply(MixerState(stems: Array(files.keys)))
        engine.prepare()
        try engine.start()
    }

    public func unload() {
        stopNodes()
        isPlaying = false
        engine.stop()
        for (_, track) in tracks { engine.detach(track.node) }
        tracks.removeAll()
        startFrame = 0
        if offline, engine.isInManualRenderingMode { engine.disableManualRenderingMode() }
    }

    // MARK: - Mixer

    public func apply(_ state: MixerState) {
        mixer = state
        for (kind, track) in tracks {
            track.node.volume = state.effectiveGain(for: kind)
            track.node.pan = max(-1, min(1, state[kind].pan))
        }
        submix.outputVolume = max(0, min(1, state.masterVolume))
    }

    // MARK: - Transport

    public var currentTime: TimeInterval {
        Double(currentFrame) / sampleRate
    }

    public func play() {
        guard !tracks.isEmpty, !isPlaying else { return }
        if startFrame >= length { startFrame = 0 }
        startAll(from: startFrame)
    }

    public func pause() {
        guard isPlaying else { return }
        startFrame = currentFrame
        stopNodes()
        isPlaying = false
    }

    public func stop() {
        stopNodes()
        isPlaying = false
        startFrame = 0
    }

    public func seek(to time: TimeInterval) {
        let frame = AVAudioFramePosition((max(0, min(time, duration)) * sampleRate).rounded())
        if isPlaying {
            startAll(from: frame)
        } else {
            startFrame = frame
        }
    }

    // MARK: - Internals

    private var currentFrame: AVAudioFramePosition {
        guard isPlaying, let node = tracks.values.first?.node,
              let renderTime = node.lastRenderTime,
              let playerTime = node.playerTime(forNodeTime: renderTime)
        else { return min(startFrame, length) }
        return min(startFrame + max(0, playerTime.sampleTime), length)
    }

    private func startAll(from frame: AVAudioFramePosition) {
        stopNodes()
        generation += 1
        let token = generation
        startFrame = frame
        let remaining = AVAudioFrameCount(max(0, length - frame))
        guard remaining > 0 else { isPlaying = false; return }

        for (index, track) in tracks.values.enumerated() {
            track.node.scheduleSegment(track.file, startingFrame: frame, frameCount: remaining, at: nil,
                                       completionCallbackType: .dataPlayedBack) { [weak self] _ in
                guard index == 0 else { return }
                Task { @MainActor in self?.segmentFinished(token) }
            }
        }
        if !engine.isRunning { try? engine.start() }
        if offline {
            for track in tracks.values { track.node.play() }
        } else {
            // One shared start time, a few render cycles ahead, for every node.
            let lead = AVAudioTime.hostTime(forSeconds: 0.05)
            let start = AVAudioTime(hostTime: mach_absolute_time() + lead)
            for track in tracks.values { track.node.play(at: start) }
        }
        isPlaying = true
    }

    private func stopNodes() {
        generation += 1   // invalidates completion callbacks from earlier schedules
        for track in tracks.values { track.node.stop() }
    }

    private func segmentFinished(_ token: Int) {
        guard token == generation, isPlaying else { return }
        isPlaying = false
        startFrame = length
        stopNodes()
        onPlaybackFinished?()
    }

    private func handleConfigurationChange() {
        // Output device changed: the engine has stopped. Resume from the same frame.
        let wasPlaying = isPlaying
        let frame = currentFrame
        stopNodes()
        isPlaying = false
        startFrame = frame
        try? engine.start()
        if wasPlaying { startAll(from: frame) }
    }

    /// Offline rendering for tests and export verification.
    func renderOffline(seconds: Double) throws -> AVAudioPCMBuffer {
        precondition(offline, "renderOffline requires offlineRendering: true")
        let total = AVAudioFrameCount(seconds * sampleRate)
        let format = engine.manualRenderingFormat
        let output = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: total)!
        let chunk = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: engine.manualRenderingMaximumFrameCount)!
        while output.frameLength < total {
            let frames = min(chunk.frameCapacity, total - output.frameLength)
            let status = try engine.renderOffline(frames, to: chunk)
            guard status == .success else { break }
            for ch in 0..<Int(format.channelCount) {
                output.floatChannelData![ch].advanced(by: Int(output.frameLength))
                    .update(from: chunk.floatChannelData![ch], count: Int(chunk.frameLength))
            }
            output.frameLength += chunk.frameLength
        }
        return output
    }
}
