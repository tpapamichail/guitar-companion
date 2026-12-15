import AppKit
import GuitarCompanionCore
import OSLog

/// Tempo, key and chords; metronome and count-in.
extension AppModel {
    func prepareAnalysis(for song: Song) {
        analysisTask?.cancel()
        guard let folder = song.stemsFolder else { return }
        if let existing = song.analysis, existing.version == SongAnalysis.currentVersion, existing.stemsFolder == folder {
            analysis = existing
            applyAnalysisToPlayer()
            return
        }
        analysis = nil
        analysisInProgress = true
        let urls = manager.stemURLs(for: song)
        let id = song.id
        let previous = song.analysis
        analysisTask = Task { [weak self] in
            let result = await Task.detached(priority: .utility) {
                Result { try AudioAnalyzer.analyze(stems: urls, stemsFolder: folder) }
            }.value
            guard let self, !Task.isCancelled, self.loadedSongID == id else { return }
            self.analysisInProgress = false
            switch result {
            case .success(var fresh):
                // Keep the user's corrections across re-analysis.
                if let previous {
                    fresh.bpmOverride = previous.bpmOverride
                    fresh.firstBeatOverride = previous.firstBeatOverride
                    fresh.keyOverride = previous.keyOverride
                    fresh.beatsPerBar = previous.beatsPerBar
                    fresh.barOffset = previous.barOffset
                }
                self.store(fresh, songID: id)
            case .failure(let error):
                Logger(subsystem: "GuitarCompanion", category: "analysis").error("\(error.localizedDescription, privacy: .public)")
            }
        }
    }

    func reanalyze() {
        guard let id = loadedSongID, var song = songs.first(where: { $0.id == id }) else { return }
        song.analysis?.version = 0
        prepareAnalysis(for: song)
    }

    private func store(_ result: SongAnalysis, songID: UUID) {
        analysis = result
        if var song = songs.first(where: { $0.id == songID }) {
            song.analysis = result
            save(song)
        }
        applyAnalysisToPlayer()
    }

    func updateAnalysis(_ transform: (inout SongAnalysis) -> Void) {
        guard var current = analysis, let id = loadedSongID else { return }
        transform(&current)
        store(current, songID: id)
    }

    // MARK: Corrections

    func setTempo(_ bpm: Double) {
        updateAnalysis { $0.setFixedTempo(bpm) }
    }

    func adjustTempo(_ transform: (Double) -> Double) {
        guard let analysis else { return }
        setTempo(transform(analysis.practiceBPM(rate: 1, at: player.currentTime)))
    }

    func followTempoChanges(_ enabled: Bool) {
        if enabled { updateAnalysis { $0.bpmOverride = nil } }
        else { adjustTempo { $0 } }
    }

    func tap() {
        if let bpm = tapTempo.tap(at: ProcessInfo.processInfo.systemUptime) { setTempo(bpm.rounded()) }
    }

    func setBeatOneAtPlayhead() {
        let time = player.currentTime
        updateAnalysis { $0.setBeatOne(at: time) }
    }

    func setKey(_ key: MusicalKey?) {
        updateAnalysis { $0.keyOverride = key == $0.detectedKey ? nil : key }
    }

    func resetAnalysisCorrections() { updateAnalysis { $0.resetCorrections() } }

    // MARK: Metronome and count-in

    func setMetronome(_ on: Bool) {
        practice.metronome = on
        player.metronomeEnabled = on
        persistPractice()
    }

    func setCountIn(bars: Int) {
        practice.countInBars = max(0, min(bars, 2))
        applyAnalysisToPlayer()
        persistPractice()
    }

    func setClickVolume(_ volume: Float) {
        practice.clickVolume = max(0, min(volume, 1))
        player.clickVolume = practice.clickVolume
        persistPractice()
    }

    /// Pushes the grid to the player: count-in tempo and the click track file.
    func applyAnalysisToPlayer() {
        player.metronomeEnabled = practice.metronome
        player.clickVolume = practice.clickVolume
        guard let analysis, let id = loadedSongID else {
            player.countIn = nil
            return
        }
        player.countIn = practice.countInBars > 0
            ? CountIn(bars: practice.countInBars, analysis: analysis) : nil

        let directory = paths.songDirectory(for: id)
        let url = directory.appendingPathComponent(analysis.clickTrackFileName)
        let frames = player.length, sampleRate = player.sampleRate, duration = player.duration
        let grid = analysis.clickGrid(duration: duration)
        clickTask?.cancel()
        clickTask = Task { [weak self] in
            let ready = await Task.detached(priority: .utility) { () -> Bool in
                if FileManager.default.fileExists(atPath: url.path) { return true }
                do {
                    let partial = url.appendingPathExtension("partial")
                    try ClickTrack.write(to: partial, beats: grid.beats, downbeats: grid.downbeats,
                                         frames: frames, sampleRate: sampleRate)
                    try FileManager.default.moveItem(at: partial, to: url)
                    // Older click tracks of this song are no longer needed.
                    let others = (try? FileManager.default.contentsOfDirectory(atPath: directory.path)) ?? []
                    for name in others where name.hasPrefix("click-") && name != url.lastPathComponent {
                        try? FileManager.default.removeItem(at: directory.appendingPathComponent(name))
                    }
                    return true
                } catch {
                    return false
                }
            }.value
            guard let self, !Task.isCancelled, ready, self.loadedSongID == id else { return }
            do { try self.player.setClickTrack(url) } catch { self.show(error) }
        }
    }

    /// Chord or key as heard after the practice transposition.
    var transposition: Int { Int(practice.pitchSemitones.rounded()) }
}
