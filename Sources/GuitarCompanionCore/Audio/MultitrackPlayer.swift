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
    private var meters: [StemKind: StemMeter] = [:]

    /// Per-channel peak after the stem fader, before master gain and limiting.
    public func meterLevel(for kind: StemKind) -> Float {
        guard isPlaying else { return 0 }
        return meters[kind]?.level(gain: mixer.effectiveGain(for: kind)) ?? 0
    }

    private var tracks: [StemKind: (node: AVAudioPlayerNode, file: AVAudioFile)] = [:]
    /// Metronome lane, scheduled exactly like a stem so it follows seeks and loops.
    private var click: (node: AVAudioPlayerNode, file: AVAudioFile)?
    /// Plays the count-in clicks before the song starts.
    private let countInNode = AVAudioPlayerNode()

    /// Recorded takes, song-length files played like stems.
    private var takes: [UUID: (node: AVAudioPlayerNode, file: AVAudioFile)] = [:]
    private var takeVolumes: [UUID: Float] = [:]

    private enum LaneID: Hashable { case stem(StemKind), click, take(UUID) }
    private struct Lane { let id: LaneID; let node: AVAudioPlayerNode; let file: AVAudioFile }
    /// Every node that plays song-aligned audio, in a stable order.
    private var lanes: [Lane] {
        tracks.keys.sorted().map { Lane(id: .stem($0), node: tracks[$0]!.node, file: tracks[$0]!.file) }
            + (click.map { [Lane(id: .click, node: $0.node, file: $0.file)] } ?? [])
            + takes.keys.sorted { $0.uuidString < $1.uuidString }
                .map { Lane(id: .take($0), node: takes[$0]!.node, file: takes[$0]!.file) }
    }

    public var metronomeEnabled = false { didSet { applyClickVolume() } }
    public var clickVolume: Float = 0.8 { didSet { applyClickVolume() } }
    /// Beats counted in before playback starts (nil = none).
    public var countIn: CountIn?
    public private(set) var sampleRate: Double = 44_100
    /// Length of the loaded stems in frames.
    public private(set) var length: AVAudioFramePosition = 0
    private var scheduledCountIn: CountIn?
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
        engine.attach(countInNode)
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
            if !offline {
                let meter = StemMeter()
                meters[kind] = meter
                node.installTap(onBus: 0, bufferSize: 1024, format: nil) { @Sendable buffer, _ in
                    meter.measure(buffer)
                }
            }
            tracks[kind] = (node, file)
        }
        engine.connect(countInNode, to: submix, format: busFormat)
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
        for (kind, track) in tracks {
            if meters[kind] != nil { track.node.removeTap(onBus: 0) }
            engine.detach(track.node)
        }
        meters.removeAll()
        tracks.removeAll()
        if let click { engine.detach(click.node) }
        click = nil
        for (_, take) in takes { engine.detach(take.node) }
        takes.removeAll()
        startFrame = 0
        if offline, engine.isInManualRenderingMode { engine.disableManualRenderingMode() }
    }

    /// Plays `url` for a loaded stem from now on (e.g. a leveled vocals copy),
    /// keeping the position and sample alignment with the other stems.
    public func replaceStem(_ kind: StemKind, with url: URL) throws {
        try replaceStems([kind: url])
    }

    /// Validate every lane before stopping playback, then reschedule just once.
    public func replaceStems(_ urls: [StemKind: URL]) throws {
        let files = try urls.mapValues { try AVAudioFile(forReading: $0) }
        for (kind, file) in files {
            guard let track = tracks[kind], file.length == length, file.processingFormat.sampleRate == sampleRate,
                  file.processingFormat.channelCount == track.file.processingFormat.channelCount else {
                throw PlayerError.mismatchedStems("replacement for \(kind.rawValue) does not match the stems")
            }
        }
        let wasPlaying = isPlaying, frame = currentFrame
        if wasPlaying { stopNodes(); isPlaying = false }
        for (kind, file) in files { tracks[kind]?.file = file }
        if wasPlaying { startAll(from: frame) } else { startFrame = frame }
    }

    /// Adds (or with nil removes) a metronome track the length of the stems.
    public func setClickTrack(_ url: URL?) throws {
        // The click file is keyed by the beat grid. Reattaching the very
        // same track would reschedule playback and interrupt a count-in.
        guard click?.file.url != url else { return }
        let wasPlaying = isPlaying, frame = currentFrame
        if wasPlaying { stopNodes(); isPlaying = false }
        if let click { engine.detach(click.node) }
        click = nil
        if let url {
            let file = try AVAudioFile(forReading: url)
            guard file.length == length, file.processingFormat.sampleRate == sampleRate else {
                throw PlayerError.mismatchedStems("click track does not match the stems")
            }
            let node = AVAudioPlayerNode()
            engine.attach(node)
            engine.connect(node, to: submix, format: file.processingFormat)
            click = (node, file)
            applyClickVolume()
        }
        if wasPlaying { startAll(from: frame) } else { startFrame = frame }
    }

    /// Replaces the recorded takes. Each file must match the stems' length and rate.
    public func setTakes(_ urls: [UUID: URL]) throws {
        var files: [UUID: AVAudioFile] = [:]
        for (id, url) in urls {
            let file = try AVAudioFile(forReading: url)
            guard file.length == length, file.processingFormat.sampleRate == sampleRate else {
                throw PlayerError.mismatchedStems("a take does not match the stems")
            }
            files[id] = file
        }
        let wasPlaying = isPlaying, frame = currentFrame
        if wasPlaying { stopNodes(); isPlaying = false }
        for (_, take) in takes { engine.detach(take.node) }
        takes.removeAll()
        for (id, file) in files {
            let node = AVAudioPlayerNode()
            engine.attach(node)
            engine.connect(node, to: submix, format: file.processingFormat)
            node.volume = takeVolumes[id] ?? 1
            takes[id] = (node, file)
        }
        if wasPlaying { startAll(from: frame) } else { startFrame = frame }
    }

    /// Per-take gain (0 mutes). Takes without an entry play at 1.
    public func setTakeVolumes(_ volumes: [UUID: Float]) {
        takeVolumes = volumes
        for (id, take) in takes { take.node.volume = max(0, volumes[id] ?? 1) }
    }

    private func applyClickVolume() {
        click?.node.volume = metronomeEnabled ? max(0, clickVolume) : 0
        countInNode.volume = max(0, clickVolume)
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

    /// Match the audible chord guide and round LRC boundaries to the same sample as seek().
    public func lyricIndex(in rows: [Lyrics.Line]) -> Int? {
        let frame = isPlaying ? wrappedFrame(audibleFrame) : currentFrame
        return Lyrics.index(in: rows, at: (Double(frame) + 0.5) / sampleRate)
    }

    private var audibleFrame: AVAudioFramePosition {
        rawFrame - AVAudioFramePosition((outputLatency * sampleRate * Double(rate)).rounded())
    }

    /// The count-in is scheduled independently of the song click. Use its
    /// start frame even when playback starts halfway through a song or loop.
    public func metronomeBeat(for analysis: SongAnalysis) -> MetronomeBeat? {
        guard isPlaying else { return nil }
        let heard = audibleFrame
        // ClickTrack rounds each onset to its nearest sample.
        if heard < startFrame {
            guard let lead = scheduledCountIn else { return nil }
            let elapsed = heard - startFrame + lead.frames(sampleRate: sampleRate)
            return MetronomeBeat.at((Double(elapsed) + 0.5) / sampleRate, bpm: lead.bpm,
                                    beatsPerBar: lead.beatsPerBar, barOffset: 0, rate: rate, countingIn: true)
        }
        guard metronomeEnabled else { return nil }
        return analysis.metronomeBeat(at: (Double(wrappedFrame(heard)) + 0.5) / sampleRate, rate: rate)
    }

    /// Follow the sound at the output, including the count-in before a seek
    /// position. Apply the latency correction before wrapping the loop.
    public func chordGuide(for analysis: SongAnalysis, transpose: Int) -> ChordGuide {
        guard isPlaying else {
            return analysis.chordGuide(at: currentTime, loop: loop, rate: rate, transpose: transpose)
        }
        let heard = audibleFrame
        let sinceStart = Double(heard - startFrame) / sampleRate
        let time = Double(wrappedFrame(heard)) / sampleRate
        return analysis.chordGuide(at: time, loop: loop, rate: rate, transpose: transpose,
                                   leadIn: scheduledCountIn != nil ? max(0, -sinceStart) : 0,
                                   justStarted: scheduledCountIn != nil && sinceStart >= 0 && sinceStart < 0.16 * Double(rate))
    }

    /// True while an A–B loop is being played.
    public var isLooping: Bool { isPlaying && scheduledLoop != nil }

    /// Seconds from rendering a frame to hearing it.
    public var outputLatency: Double {
        guard !offline else { return 0 }
        return engine.outputNode.presentationLatency + timePitch.latency + limiter.latency
    }

    /// Song time (s) being rendered at a host time; negative during the
    /// count-in, nil when stopped. Not wrapped for loops.
    public func songTime(atHostTime hostTime: UInt64) -> Double? {
        songTime(atClock: AVAudioTime.seconds(forHostTime: hostTime))
    }

    func songTime(atClock seconds: Double) -> Double? {
        guard isPlaying else { return nil }
        let frames = Double(anchorFrame) + (seconds - anchorOutputSeconds) * sampleRate * Double(rate)
        return frames / sampleRate
    }

    public func play() {
        guard !tracks.isEmpty, !isPlaying else { return }
        if startFrame >= length { startFrame = 0 }
        startAll(from: startFrame, countingIn: true)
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
        return wrappedFrame(rawFrame)
    }

    private func wrappedFrame(_ raw: AVAudioFramePosition) -> AVAudioFramePosition {
        if raw < startFrame { return startFrame }   // counting in
        if let loop = scheduledLoop, raw >= loop.end {
            return loop.start + (raw - loop.end) % (loop.end - loop.start)
        }
        return min(raw, length)
    }

    private func frame(_ time: TimeInterval) -> AVAudioFramePosition {
        min(max(AVAudioFramePosition((time * sampleRate).rounded()), 0), length)
    }

    private func startAll(from requested: AVAudioFramePosition, countingIn: Bool = false) {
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

        // Count-in: every song lane starts `lead` frames late; the clicks fill the gap.
        let countIn = countingIn ? self.countIn?.starting(at: Double(frame) / sampleRate) : nil
        let lead = countIn?.frames(sampleRate: sampleRate) ?? 0
        scheduledCountIn = lead > 0 ? countIn : nil
        if lead > 0, let countIn {
            let period = 60 / countIn.bpm
            let beats = (0..<countIn.beats).map { Double($0) * period }
            let downbeats = Set(stride(from: 0, to: countIn.beats, by: countIn.beatsPerBar))
            countInNode.scheduleBuffer(ClickTrack.buffer(beats: beats, downbeats: downbeats, groups: countIn.groups,
                                                        frames: lead, sampleRate: sampleRate), at: nil)
        }
        let delayed = lead > 0 ? AVAudioTime(sampleTime: lead, atRate: sampleRate) : nil

        if let loop = scheduledLoop {
            loopTails = makeLoopTails(start: loop.start, end: loop.end)
            let bodyEnd = loop.end - loopTailLength
            for lane in lanes {
                var when = delayed
                if frame < bodyEnd {
                    lane.node.scheduleSegment(lane.file, startingFrame: frame,
                                              frameCount: AVAudioFrameCount(bodyEnd - frame), at: when)
                    when = nil
                }
                if let tail = loopTails[lane.id] {
                    let skip = AVAudioFrameCount(max(0, frame - bodyEnd))
                    lane.node.scheduleBuffer(skip == 0 ? tail : Self.slice(tail, from: skip), at: when)
                }
            }
        } else {
            for (index, lane) in lanes.enumerated() {
                lane.node.scheduleSegment(lane.file, startingFrame: frame, frameCount: remaining, at: delayed,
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
        anchorFrame = frame - lead
        let nodes = lanes.map(\.node) + (lead > 0 ? [countInNode] : [])
        if offline {
            anchorOutputSeconds = outputSeconds
            for node in nodes { node.play() }
        } else {
            // One shared start time, a few render cycles ahead, for every node.
            let leadSeconds = 0.05
            let start = AVAudioTime(hostTime: mach_absolute_time() + AVAudioTime.hostTime(forSeconds: leadSeconds))
            anchorOutputSeconds = outputSeconds + leadSeconds
            for node in nodes { node.play(at: start) }
        }
        isPlaying = true
    }

    private func stopNodes() {
        generation += 1   // invalidates completion callbacks from earlier schedules
        for lane in lanes { lane.node.stop() }
        countInNode.stop()
    }

    private func scheduleLoopCopy(_ token: Int) {
        guard token == generation, let loop = scheduledLoop else { return }
        let body = AVAudioFrameCount(loop.end - loopTailLength - loop.start)
        let scheduleNext: @Sendable (AVAudioPlayerNodeCompletionCallbackType) -> Void = { [weak self] _ in
            Task { @MainActor in self?.scheduleLoopCopy(token) }
        }
        for (index, lane) in lanes.enumerated() {
            // Only the first lane queues another copy for the whole mix.
            let next = index == 0 ? scheduleNext : nil
            if let tail = loopTails[lane.id] {
                lane.node.scheduleSegment(lane.file, startingFrame: loop.start, frameCount: body, at: nil)
                lane.node.scheduleBuffer(tail, at: nil, completionCallbackType: .dataConsumed, completionHandler: next)
            } else {
                lane.node.scheduleSegment(lane.file, startingFrame: loop.start, frameCount: body, at: nil,
                                          completionCallbackType: .dataConsumed, completionHandler: next)
            }
        }
    }

    // MARK: - Loop crossfade

    /// Length of the equal-power crossfade at the loop boundary.
    private static let loopCrossfadeSeconds = 0.015
    /// Crossfaded last frames of the loop, per stem (empty when no crossfade fits).
    private var loopTails: [LaneID: AVAudioPCMBuffer] = [:]
    private var loopTailLength: AVAudioFramePosition {
        loopTails.values.first.map { AVAudioFramePosition($0.frameLength) } ?? 0
    }

    /// The loop's last `n` frames blended into the `n` frames just before its
    /// start, so the wrap continues into the start without a discontinuity.
    /// Timing is unchanged: the tail replaces, not extends, the loop's end.
    private func makeLoopTails(start: AVAudioFramePosition, end: AVAudioFramePosition) -> [LaneID: AVAudioPCMBuffer] {
        let n = min(AVAudioFramePosition(Self.loopCrossfadeSeconds * sampleRate), start, (end - start) / 4)
        guard n > 0 else { return [:] }
        var tails: [LaneID: AVAudioPCMBuffer] = [:]
        for lane in lanes {
            guard let reader = try? AVAudioFile(forReading: lane.file.url),
                  let outgoing = Self.read(reader, from: end - n, count: n),
                  let incoming = Self.read(reader, from: start - n, count: n) else { return [:] }
            for ch in 0..<Int(outgoing.format.channelCount) {
                let out = outgoing.floatChannelData![ch], inc = incoming.floatChannelData![ch]
                for i in 0..<Int(n) {
                    let phase = Float.pi / 2 * (Float(i) + 0.5) / Float(n)
                    out[i] = out[i] * cos(phase) + inc[i] * sin(phase)
                }
            }
            tails[lane.id] = outgoing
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
