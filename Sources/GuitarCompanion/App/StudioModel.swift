@preconcurrency import AVFoundation
import AppKit
import CoreAudioKit
import GuitarCompanionCore
import Observation

/// Guitar input, tuner, take recording and practice statistics.
/// Audio rules live in GuitarCompanionCore; this wires them to the UI.
@Observable
@MainActor
final class StudioModel {
    // Input & effects
    var settings: RigSettings {
        didSet {
            rig?.settings = settings
            Self.store(settings)
        }
    }
    private let input = GuitarInputSession()
    var isInputOn: Bool { input.rig != nil }
    private(set) var inputDevices: [AudioDevice] = []
    private(set) var plugins: [PluginInfo] = []
    private(set) var latency: Double = 0
    var rig: GuitarRig? { input.rig }

    // Tuner
    private(set) var tuning: TunerReading?
    private(set) var inputPeak: Float = 0
    private(set) var isClipping = false
    var reference: Double = UserDefaults.standard.object(forKey: "tunerReference") as? Double ?? 440 {
        didSet { UserDefaults.standard.set(reference, forKey: "tunerReference") }
    }

    // Recording
    var isRecording: Bool { recording != nil || input.isOpeningForTake }
    private(set) var isProcessingTake = false
    fileprivate var recording: Recording?

    // Statistics
    private(set) var stats = PracticeStats(sessions: [], now: Date())
    private var tracker = PracticeTracker()

    weak var app: AppModel?

    init() {
        settings = Self.loadSettings()
    }

    // MARK: - Input

    func refreshDevices() {
        inputDevices = AudioDevices.inputs()
        plugins = GuitarRig.availablePlugins()
    }

    func setInput(_ on: Bool) async {
        if on {
            _ = await openInput(for: .manual)
        } else {
            stopRecording()
            input.close()
            resetInputDisplay()
        }
    }

    private func openInput(for purpose: GuitarInputSession.Purpose) async -> GuitarRig? {
        do {
            let opened = try await input.open(for: purpose) {
                guard await Self.microphoneAccess() else {
                    app?.alert = AlertContent(
                        title: String(localized: "Microphone Access Needed", bundle: .appStrings),
                        message: String(localized: "Allow Guitar Companion to use the microphone in System Settings → Privacy & Security → Microphone, then try again.", bundle: .appStrings))
                    return nil
                }
                let candidate = try GuitarRig()
                candidate.settings = settings
                if let plugin = settings.plugin { try? await candidate.loadPlugin(plugin) }
                attachTuner(to: candidate)
                return candidate
            }
            guard let opened, opened === rig else { return nil }
            latency = opened.monitoringLatency
            return opened
        } catch {
            app?.show(error)
            return nil
        }
    }

    private func resetInputDisplay() {
        tuning = nil
        inputPeak = 0
        isClipping = false
        latency = 0
    }

    /// Device changes end a take. Only a manually enabled input should restart.
    func restartInput() {
        guard isInputOn || input.isOpeningForTake else { return }
        let restart = input.isManual
        stopRecording()
        input.close()
        resetInputDisplay()
        if restart { Task { await setInput(true) } }
    }

    func loadPlugin(_ reference: PluginReference?) {
        settings.plugin = reference
        guard let rig else { return }
        Task {
            do {
                try await rig.loadPlugin(reference)
                guard self.rig === rig else { return }
                latency = rig.monitoringLatency
            } catch {
                guard self.rig === rig else { return }
                settings.plugin = nil
                app?.show(error)
            }
        }
    }

    private var pluginWindow: NSWindow?

    /// Opens the Audio Unit's own editor, if it has one.
    func showPluginInterface() {
        guard let unit = rig?.plugin?.auAudioUnit else { return }
        let title = plugins.first { $0.reference == settings.plugin }?.name ?? "Audio Unit"
        unit.requestViewController { [weak self] controller in
            Task { @MainActor in
                guard let self, let controller else { return }
                self.pluginWindow?.close()
                let window = NSWindow(contentViewController: controller)
                window.title = title
                window.styleMask.insert(.closable)
                window.isReleasedWhenClosed = false
                window.makeKeyAndOrderFront(nil)
                self.pluginWindow = window
            }
        }
    }

    private func attachTuner(to rig: GuitarRig) {
        let analyser = TunerAnalyser(sampleRate: rig.sampleRate)
        rig.onDryInput = { [weak self, weak rig] samples in
            guard let update = analyser.feed(samples) else { return }
            Task { @MainActor [weak self, weak rig] in
                guard let self, let rig, self.rig === rig else { return }
                self.receive(update)
            }
        }
    }

    private func receive(_ update: TunerStream.Update) {
        inputPeak = update.peak
        isClipping = update.isClipping
        tuning = update.pitch.flatMap { $0.clarity > 0.85 ? TunerReading(frequency: $0.frequency, reference: reference) : nil }
    }

    // MARK: - Recording

    /// Recording needs the input, a loaded song and no active A–B loop.
    var recordingBlockReason: String? {
        switch RecordingBlock.reason(loaded: app?.loadedSongID != nil, looping: app?.loop != nil, saving: isProcessingTake) {
        case .noSong: String(localized: "Open a song with stems first.", bundle: .appStrings)
        case .loop: String(localized: "Clear the A–B loop to record a take.", bundle: .appStrings)
        case .saving: String(localized: "The previous take is still being saved.", bundle: .appStrings)
        case nil: nil
        }
    }

    func toggleRecording() async {
        if isRecording { stopRecording(); return }
        if let reason = recordingBlockReason {
            app?.alert = AlertContent(title: String(localized: "Cannot Record", bundle: .appStrings), message: reason)
            return
        }
        guard let app, let songID = app.loadedSongID,
              let rig = await openInput(for: .take), self.rig === rig else { return }
        guard app.loadedSongID == songID, recordingBlockReason == nil else {
            endTakeInput()
            return
        }
        let raw = FileManager.default.temporaryDirectory.appendingPathComponent("take-\(UUID().uuidString).caf")
        do {
            let recorder = try TakeRecorder(url: raw, sampleRate: rig.sampleRate)
            if !app.isPlaying { app.togglePlayback() }
            let now = mach_absolute_time()
            guard let songNow = app.player.songTime(atHostTime: now) else { throw TakeError.empty }
            recording = Recording(songID: songID, recorder: recorder, raw: raw,
                                  clock: AVAudioTime.seconds(forHostTime: now), song: songNow,
                                  rate: Double(app.player.rate), pitch: app.player.pitchSemitones,
                                  compensation: rig.inputLatency + app.player.outputLatency + settings.latencyNudgeMS / 1000,
                                  stemFrames: app.player.length, stemSampleRate: app.player.sampleRate)
            rig.onCapture = { buffer, time in recorder.append(buffer, at: time) }
        } catch {
            endTakeInput()
            try? FileManager.default.removeItem(at: raw)
            app.show(error)
        }
    }

    private func endTakeInput() {
        input.endTake()
        if !isInputOn { resetInputDisplay() }
    }

    /// Ends the take; called on any transport change that would break its alignment.
    func stopRecording() {
        guard isRecording else { return }
        endTakeInput()
        guard let recording else { return }
        self.recording = nil
        guard let app, let song = app.songs.first(where: { $0.id == recording.songID }) else {
            try? FileManager.default.removeItem(at: recording.raw)
            return
        }
        let id = UUID()
        let manager = app.manager
        isProcessingTake = true
        Task {
            defer { isProcessingTake = false; try? FileManager.default.removeItem(at: recording.raw) }
            do {
                let raw = try recording.recorder.finish()
                let first = AVAudioTime.seconds(forHostTime: raw.firstHostTime) - recording.compensation
                let start = recording.song + (first - recording.clock) * recording.rate
                let destination = try manager.newTakeURL(for: song, id: id)
                // Takes must match the stems, which may differ in rate from the original file.
                let length = recording.stemFrames, rate = recording.stemSampleRate
                let range = try await Task.detached(priority: .userInitiated) {
                    try TakeRenderer.render(raw: raw.url, songStart: start, rate: Float(recording.rate),
                                            pitchSemitones: recording.pitch, songFrames: length,
                                            songSampleRate: rate, to: destination)
                }.value
                guard var current = app.songs.first(where: { $0.id == song.id }) else { return }
                current.takes.append(Take(id: id, name: current.nextTakeName(prefix: String(localized: "Take", bundle: .appStrings)),
                                          fileName: manager.relativeTakePath(id), date: Date(),
                                          start: range.lowerBound, end: range.upperBound, rate: recording.rate))
                app.save(current)
                app.reloadTakes()
            } catch TakeError.empty {
                // Stopped before any audio arrived: nothing to keep.
            } catch {
                app.show(error)
            }
        }
    }

    fileprivate struct Recording {
        let songID: UUID
        let recorder: TakeRecorder
        let raw: URL
        /// Host seconds ↔ song seconds at the moment recording started.
        let clock: Double
        let song: Double
        let rate: Double
        let pitch: Float
        let compensation: Double
        let stemFrames: AVAudioFramePosition
        let stemSampleRate: Double
    }

    // MARK: - Statistics

    func playbackStarted(song: UUID) {
        if let closed = tracker.playbackStarted(song: song, at: Date()) { record(closed) }
    }

    func playbackStopped() {
        tracker.playbackStopped(at: Date())
    }

    func finishSession() {
        if let closed = tracker.finish(at: Date()) { record(closed) }
    }

    private func record(_ session: PracticeSession) {
        do { try app?.manager.store.record(session) } catch { app?.show(error) }
        refreshStats()
    }

    func refreshStats() {
        let sessions = (try? app?.manager.store.sessions()) ?? []
        stats = PracticeStats(sessions: sessions, now: Date())
    }

    // MARK: - Persistence & permission

    private static func loadSettings() -> RigSettings {
        guard let data = UserDefaults.standard.data(forKey: "rigSettings"),
              let settings = try? JSONDecoder().decode(RigSettings.self, from: data) else { return .preset(.clean) }
        return settings
    }

    private static func store(_ settings: RigSettings) {
        if let data = try? JSONEncoder().encode(settings) { UserDefaults.standard.set(data, forKey: "rigSettings") }
    }

    private static func microphoneAccess() async -> Bool {
        switch AVCaptureDevice.authorizationStatus(for: .audio) {
        case .authorized: return true
        case .notDetermined: return await AVCaptureDevice.requestAccess(for: .audio)
        default: return false
        }
    }
}

/// Runs the tuner off the main thread; returns at most one update per call.
private final class TunerAnalyser: @unchecked Sendable {
    private let lock = NSLock()
    private var stream: TunerStream

    init(sampleRate: Double) { stream = TunerStream(sampleRate: sampleRate) }

    func feed(_ samples: [Float]) -> TunerStream.Update? {
        lock.withLock { stream.feed(samples).last }
    }
}

#if DEBUG
extension StudioModel {
    /// Debug walkthrough: records a synthetic take through the same alignment
    /// and storage path as a live one, without opening the microphone.
    /// The capture holds a 440 Hz burst `burstAt` seconds after recording starts.
    func debugRecordSynthetic(seconds: Double, burstAt: Double) async {
        guard let app, let songID = app.loadedSongID, recordingBlockReason == nil else { return }
        let sampleRate = 48_000.0
        let raw = FileManager.default.temporaryDirectory.appendingPathComponent("take-\(UUID().uuidString).caf")
        guard let recorder = try? TakeRecorder(url: raw, sampleRate: sampleRate) else { return }
        if !app.isPlaying { app.togglePlayback() }
        let now = mach_absolute_time()
        guard let songNow = app.player.songTime(atHostTime: now) else { return }
        recording = Recording(songID: songID, recorder: recorder, raw: raw, clock: AVAudioTime.seconds(forHostTime: now),
                              song: songNow, rate: Double(app.player.rate), pitch: app.player.pitchSemitones,
                              compensation: 0, stemFrames: app.player.length, stemSampleRate: app.player.sampleRate)
        let format = AVAudioFormat(standardFormatWithSampleRate: sampleRate, channels: 2)!
        let chunk = 1_024, total = Int(seconds * sampleRate)
        for start in stride(from: 0, to: total, by: chunk) {
            let buffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: AVAudioFrameCount(chunk))!
            buffer.frameLength = AVAudioFrameCount(chunk)
            for i in 0..<chunk {
                let n = start + i, t = Double(n) / sampleRate
                let v: Float = (burstAt..<(burstAt + 0.05)).contains(t) ? 0.5 * Float(sin(2 * .pi * 440 * t)) : 0
                buffer.floatChannelData![0][i] = v
                buffer.floatChannelData![1][i] = v
            }
            let host = now + AVAudioTime.hostTime(forSeconds: Double(start) / sampleRate)
            recorder.append(buffer, at: AVAudioTime(hostTime: host))
        }
        try? await Task.sleep(for: .seconds(seconds))
        stopRecording()
        while isProcessingTake { try? await Task.sleep(for: .milliseconds(100)) }
        print(String(format: "[automation] synthetic take: recording started at song %.3f s, rate %.2f, burst expected at song %.3f s",
                     songNow, app.player.rate, songNow + burstAt * Double(app.player.rate)))
    }
}
#endif
