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
///        → time-pitch (speed, transpose) → peak limiter (clip protection)
///        → main mixer → output.
///
/// Speed and pitch are applied once, after the stems are summed, so they can
/// never make stems drift apart.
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
    private let timePitch = AVAudioUnitTimePitch()
    private let limiter: AVAudioUnitEffect
    private let offline: Bool
    private var tracks: [StemKind: (node: AVAudioPlayerNode, file: AVAudioFile)] = [:]
    private var sampleRate: Double = 44_100
    private var length: AVAudioFramePosition = 0
    private var startFrame: AVAudioFramePosition = 0
    private var generation = 0
    private var mixer = MixerState(stems: [])
    /// Loop bounds of the current schedule, in frames (nil when not looping).
    private var scheduledLoop: (start: AVAudioFramePosition, end: AVAudioFramePosition)?
    /// Seconds of loop audio scheduled ahead of the playhead.
    private static let loopLookahead: Double = 30
    /// Playhead clock. The time-pitch unit reads ahead of what is heard, so the
    /// position is derived from output time since the shared start, scaled by rate:
    /// position = anchorFrame + outputSecondsSinceAnchor × sampleRate × rate.
    private var anchorFrame: AVAudioFramePosition = 0
    private var anchorOutputSeconds: Double = 0

    public nonisolated static let rateRange = MultitrackPlayerLimits.rate
    public nonisolated static let pitchRange = MultitrackPlayerLimits.pitch

    /// Playback speed (1 = original) without changing pitch.
    public var rate: Float = 1 {
        willSet { if isPlaying { reanchor() } }
        didSet {
            rate = min(max(rate, Self.rateRange.lowerBound), Self.rateRange.upperBound)
            timePitch.rate = rate
        }
    }

    /// Transposition in semitones without changing tempo.
    public var pitchSemitones: Float = 0 {
        didSet {
            pitchSemitones = min(max(pitchSemitones, Self.pitchRange.lowerBound), Self.pitchRange.upperBound)
            timePitch.pitch = pitchSemitones * 100
        }
    }

    /// Active A–B loop. Changing it while playing reschedules from the playhead.
    public var loop: LoopRegion? {
        didSet {
            guard loop != oldValue, isPlaying else { return }
            startAll(from: currentFrame)
        }
    }

    public init(offlineRendering: Bool = false) throws {
        offline = offlineRendering
        limiter = AVAudioUnitEffect(audioComponentDescription: AudioComponentDescription(
            componentType: kAudioUnitType_Effect, componentSubType: kAudioUnitSubType_PeakLimiter,
            componentManufacturer: kAudioUnitManufacturer_Apple, componentFlags: 0, componentFlagsMask: 0))
        engine.attach(submix)
        engine.attach(timePitch)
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
        engine.connect(submix, to: timePitch, format: busFormat)
        engine.connect(timePitch, to: limiter, format: busFormat)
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

    /// Monotonic output clock in seconds. Offline: frames rendered so far.
    /// Realtime: host time, which keeps running when the engine stops for a
    /// device change (the engine's render time would vanish and reset).
    private var outputSeconds: Double {
        if offline { return Double(engine.manualRenderingSampleTime) / engine.manualRenderingFormat.sampleRate }
        return AVAudioTime.seconds(forHostTime: mach_absolute_time())
    }

    /// Unwrapped source frames played since `startFrame` (counts through loop copies).
    private var rawFrame: AVAudioFramePosition {
        let elapsed = max(0, outputSeconds - anchorOutputSeconds)
        return anchorFrame + AVAudioFramePosition(elapsed * sampleRate * Double(rate))
    }

    private func reanchor() {
        anchorFrame = rawFrame
        anchorOutputSeconds = max(outputSeconds, anchorOutputSeconds)
    }

    private var currentFrame: AVAudioFramePosition {
        guard isPlaying else { return min(startFrame, length) }
        let raw = rawFrame
        if let loop = scheduledLoop, raw >= loop.end {
            return loop.start + (raw - loop.end) % (loop.end - loop.start)
        }
        return min(raw, length)
    }

    private func frame(_ time: TimeInterval) -> AVAudioFramePosition {
        min(max(AVAudioFramePosition((time * sampleRate).rounded()), 0), length)
    }

    private func startAll(from requested: AVAudioFramePosition) {
        stopNodes()
        generation += 1
        let token = generation
        var frame = requested
        scheduledLoop = nil
        loopTails = [:]
        if let loop {
            let bounds = (start: self.frame(loop.start), end: self.frame(loop.end))
            if bounds.end - bounds.start > 0 {
                if frame < bounds.start || frame >= bounds.end { frame = bounds.start }
                scheduledLoop = bounds
            }
        }
        startFrame = frame
        let end = scheduledLoop?.end ?? length
        let remaining = AVAudioFrameCount(max(0, end - frame))
        guard remaining > 0 else { isPlaying = false; return }

        if let loop = scheduledLoop {
            loopTails = makeLoopTails(start: loop.start, end: loop.end)
            let bodyEnd = loop.end - loopTailLength
            for (kind, track) in tracks {
                if frame < bodyEnd {
                    track.node.scheduleSegment(track.file, startingFrame: frame,
                                               frameCount: AVAudioFrameCount(bodyEnd - frame), at: nil)
                }
                if let tail = loopTails[kind] {
                    let skip = AVAudioFrameCount(max(0, frame - bodyEnd))
                    track.node.scheduleBuffer(skip == 0 ? tail : Self.slice(tail, from: skip), at: nil)
                }
            }
        } else {
            for (index, track) in tracks.values.enumerated() {
                track.node.scheduleSegment(track.file, startingFrame: frame, frameCount: remaining, at: nil,
                                           completionCallbackType: .dataPlayedBack) { [weak self] _ in
                    guard index == 0 else { return }
                    Task { @MainActor in self?.segmentFinished(token) }
                }
            }
        }
        if let loop = scheduledLoop {
            // Identical loop segments on every node keep the stems sample-aligned
            // across wraps; more are queued as earlier ones finish.
            let copies = max(2, Int((Self.loopLookahead * sampleRate / Double(loop.end - loop.start)).rounded(.up)))
            for _ in 0..<copies { scheduleLoopCopy(token) }
        }
        if !engine.isRunning { try? engine.start() }
        timePitch.reset()  // drop audio buffered before the seek
        anchorFrame = frame
        if offline {
            anchorOutputSeconds = outputSeconds
            for track in tracks.values { track.node.play() }
        } else {
            // One shared start time, a few render cycles ahead, for every node.
            let leadSeconds = 0.05
            let start = AVAudioTime(hostTime: mach_absolute_time() + AVAudioTime.hostTime(forSeconds: leadSeconds))
            anchorOutputSeconds = outputSeconds + leadSeconds
            for track in tracks.values { track.node.play(at: start) }
        }
        isPlaying = true
    }

    private func stopNodes() {
        generation += 1   // invalidates completion callbacks from earlier schedules
        for track in tracks.values { track.node.stop() }
    }

    private func scheduleLoopCopy(_ token: Int) {
        guard token == generation, let loop = scheduledLoop else { return }
        let body = AVAudioFrameCount(loop.end - loopTailLength - loop.start)
        let first = tracks.keys.min()
        for (kind, track) in tracks {
            let next: AVAudioNodeCompletionHandler? = kind == first ? { [weak self] in
                Task { @MainActor in self?.scheduleLoopCopy(token) }
            } : nil
            if let tail = loopTails[kind] {
                track.node.scheduleSegment(track.file, startingFrame: loop.start, frameCount: body, at: nil)
                track.node.scheduleBuffer(tail, at: nil, completionCallbackType: .dataConsumed) { _ in next?() }
            } else {
                track.node.scheduleSegment(track.file, startingFrame: loop.start, frameCount: body, at: nil,
                                           completionCallbackType: .dataConsumed) { _ in next?() }
            }
        }
    }

    // MARK: - Loop crossfade

    /// Length of the equal-power crossfade at the loop boundary.
    private static let loopCrossfadeSeconds = 0.015
    /// Crossfaded last frames of the loop, per stem (empty when no crossfade fits).
    private var loopTails: [StemKind: AVAudioPCMBuffer] = [:]
    private var loopTailLength: AVAudioFramePosition {
        loopTails.values.first.map { AVAudioFramePosition($0.frameLength) } ?? 0
    }

    /// The loop's last `n` frames blended into the `n` frames just before its
    /// start, so the wrap continues into the start without a discontinuity.
    /// Timing is unchanged: the tail replaces, not extends, the loop's end.
    private func makeLoopTails(start: AVAudioFramePosition, end: AVAudioFramePosition) -> [StemKind: AVAudioPCMBuffer] {
        let n = min(AVAudioFramePosition(Self.loopCrossfadeSeconds * sampleRate), start, (end - start) / 4)
        guard n > 0 else { return [:] }
        var tails: [StemKind: AVAudioPCMBuffer] = [:]
        for (kind, track) in tracks {
            guard let reader = try? AVAudioFile(forReading: track.file.url),
                  let outgoing = Self.read(reader, from: end - n, count: n),
                  let incoming = Self.read(reader, from: start - n, count: n) else { return [:] }
            for ch in 0..<Int(outgoing.format.channelCount) {
                let out = outgoing.floatChannelData![ch], inc = incoming.floatChannelData![ch]
                for i in 0..<Int(n) {
                    let phase = Float.pi / 2 * (Float(i) + 0.5) / Float(n)
                    out[i] = out[i] * cos(phase) + inc[i] * sin(phase)
                }
            }
            tails[kind] = outgoing
        }
        return tails
    }

    private static func read(_ file: AVAudioFile, from frame: AVAudioFramePosition,
                             count: AVAudioFramePosition) -> AVAudioPCMBuffer? {
        guard let buffer = AVAudioPCMBuffer(pcmFormat: file.processingFormat, frameCapacity: AVAudioFrameCount(count)) else { return nil }
        file.framePosition = frame
        guard (try? file.read(into: buffer, frameCount: AVAudioFrameCount(count))) != nil,
              buffer.frameLength == AVAudioFrameCount(count) else { return nil }
        return buffer
    }

    private static func slice(_ buffer: AVAudioPCMBuffer, from offset: AVAudioFrameCount) -> AVAudioPCMBuffer {
        let count = buffer.frameLength - min(offset, buffer.frameLength)
        let out = AVAudioPCMBuffer(pcmFormat: buffer.format, frameCapacity: max(count, 1))!
        out.frameLength = count
        for ch in 0..<Int(buffer.format.channelCount) {
            out.floatChannelData![ch].update(from: buffer.floatChannelData![ch].advanced(by: Int(offset)), count: Int(count))
        }
        return out
    }

    private func segmentFinished(_ token: Int) {
        guard token == generation, isPlaying, scheduledLoop == nil else { return }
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

    /// Test hook: the engine stops, then the system posts a configuration change.
    func simulateConfigurationChange() {
        engine.stop()
        handleConfigurationChange()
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
