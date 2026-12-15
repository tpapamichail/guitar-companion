#if DEBUG
import AppKit
@preconcurrency import AVFoundation
import GuitarCompanionCore

/// Debug-only scripted walkthrough of the real UI, used to verify the
/// end-to-end flow and capture window snapshots without any system
/// permission (a process may always render its own views).
///
///   GuitarCompanion -GCDebugRoot /tmp/lib -GCDebugImport song.wav \
///                   -GCDebugSnapshotDir /tmp/shots [-AppleLanguages '(el)']
@MainActor
enum DebugAutomation {
    static var libraryRoot: URL? {
        UserDefaults.standard.string(forKey: "GCDebugRoot").map { URL(fileURLWithPath: $0, isDirectory: true) }
    }

    static func runIfRequested(_ model: AppModel) {
        let defaults = UserDefaults.standard
        guard let importPath = defaults.string(forKey: "GCDebugImport"),
              let shots = defaults.string(forKey: "GCDebugSnapshotDir") else { return }
        let dir = URL(fileURLWithPath: shots, isDirectory: true)
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        Task {
            func report(_ text: String) { print("[automation] \(text)"); fflush(stdout) }
            try? await Task.sleep(for: .seconds(1.5))
            snapshot(dir, "0-empty")
            while case .connecting = model.workerStatus { try? await Task.sleep(for: .milliseconds(200)) }
            report("worker: \(model.workerStatus)")
            await model.importFiles([URL(fileURLWithPath: importPath)])
            try? await Task.sleep(for: .seconds(0.8))
            snapshot(dir, "1-imported")
            guard let song = model.selectedSong else { report("FAIL import"); NSApp.terminate(nil); return }
            report("imported \(song.title) \(song.durationSeconds)s")
            model.editingInfo = song
            try? await Task.sleep(for: .seconds(0.8))
            snapshot(dir, "1b-edit-info", window: "")
            model.editingInfo = nil
            model.updateInfo(of: song, title: "Funk Practice", artist: "Test Band", album: "Loops")
            try? await Task.sleep(for: .seconds(0.5))
            report("info: \(model.selectedSong?.title ?? "-") / \(model.selectedSong?.artist ?? "-") / \(model.selectedSong?.album ?? "-")")
            snapshot(dir, "1c-renamed")
            if let mode = defaults.string(forKey: "GCDebugMode").flatMap(SeparationMode.init(rawValue:)) {
                model.mode = mode
                if let tier = model.selection.defaultTier(for: mode) { model.quality = tier }
            }
            if let tier = defaults.string(forKey: "GCDebugQuality").flatMap(QualityTier.init(rawValue:)) {
                model.quality = tier
            }
            try? await Task.sleep(for: .seconds(0.5))
            snapshot(dir, "1d-setup")
            model.startSeparation(for: song)
            var captured = false
            while model.job != nil {
                if !captured, model.job?.stage == .separating || (model.job?.fraction ?? 0) > 0 {
                    try? await Task.sleep(for: .milliseconds(300))
                    snapshot(dir, "2-separating"); captured = true
                }
                try? await Task.sleep(for: .milliseconds(100))
            }
            if !captured { snapshot(dir, "2-separating-missed") }
            try? await Task.sleep(for: .seconds(0.8))
            guard let separated = model.selectedSong, separated.hasStems, model.loadedSongID == separated.id else {
                report("FAIL separation: \(model.alert?.message ?? "no stems")"); snapshot(dir, "FAIL"); NSApp.terminate(nil); return
            }
            report("stems: \(separated.stems.keys.sorted().map(\.rawValue)) model \(separated.separation?.modelName ?? "-")")
            model.togglePlayback()
            try? await Task.sleep(for: .seconds(1.5))
            if separated.stems[.guitar] != nil {
                model.applyPreset(.guitarPractice)
                model.setRate(0.75)
                model.setPitch(-2)
                model.setLoop(LoopRegion(start: 8, end: 16))
                model.saveCurrentLoop()
                model.seek(to: 9)
            } else {
                model.updateMixer { $0[.instrumental].isMuted = true; $0[.vocals].volume = 0.7 }
                let before = model.player.currentTime
                model.updateMixer { $0.stabilizeBacking = true }
                for _ in 0..<200 where model.backingTask != nil { try? await Task.sleep(for: .milliseconds(50)) }
                report("steady backing on=\(model.mixer?.stabilizeBacking == true) playing=\(model.player.isPlaying)")
                model.setVocalLeveling(true)
                try? await Task.sleep(for: .milliseconds(100))
                let busy = model.isLevelingVocals
                for _ in 0..<200 where model.isLevelingVocals { try? await Task.sleep(for: .milliseconds(50)) }
                let leveled = model.manager.stemURLs(for: separated)[.vocals]!
                    .deletingLastPathComponent().appendingPathComponent("vocals.leveled.wav")
                report(String(format: "vocal leveling on=%@ busySeen=%@ file=%@ playing=%@ t %.2f→%.2f",
                              model.mixer?.vocalLeveling == true ? "yes" : "no", busy ? "yes" : "no",
                              FileManager.default.fileExists(atPath: leveled.path) ? "yes" : "no",
                              model.isPlaying ? "yes" : "no", before, model.player.currentTime))
                snapshot(dir, "3b-vocal-leveling")
            }
            try? await Task.sleep(for: .seconds(1.2))
            report(String(format: "playing=%@ t=%.2f", model.isPlaying ? "yes" : "no", model.player.currentTime))
            for _ in 0..<300 where model.analysis == nil { try? await Task.sleep(for: .milliseconds(100)) }
            if let a = model.analysis {
                let chords = a.chords.compactMap { $0.chord?.name }
                report(String(format: "analysis bpm=%.1f (conf %.2f) firstBeat=%.3f key=%@ (conf %.2f) chords=%d: %@",
                              a.bpm, a.bpmConfidence, a.firstBeat, a.key?.name ?? "-", a.keyConfidence,
                              chords.count, chords.prefix(12).joined(separator: " ")))
                model.setMetronome(true)
                model.setCountIn(bars: 1)
                try? await Task.sleep(for: .seconds(1.5))
                report("metronome=\(model.practice.metronome) countIn=\(model.practice.countInBars)")
            } else {
                report("FAIL analysis did not finish")
            }
            if let path = defaults.string(forKey: "GCDebugLyrics"), var track = model.selectedSong {
                model.stopPlayback()
                model.setLoop(nil)
                track.lyrics = try? Lyrics.read(URL(fileURLWithPath: path))
                model.save(track)
                model.seek(to: 9)
                model.practiceDisplay = .lyrics
                try? await Task.sleep(for: .seconds(0.7))
                snapshot(dir, "lyrics")
                model.editingLyrics = true
                try? await Task.sleep(for: .seconds(0.7))
                snapshot(dir, "lyrics-editor", window: "")
                model.editingLyrics = false
                model.practiceDisplay = .songbook
                model.setPitch(2)
                try? await Task.sleep(for: .seconds(0.7))
                snapshot(dir, "songbook")
                model.focusMode = true
                model.seek(to: 15)
                try? await Task.sleep(for: .seconds(0.7))
                snapshot(dir, "songbook-focus")
                report("lyrics: \(track.lyrics != nil)")
                NSApp.terminate(nil)
                return
            }
            // Phase 4: a synthetic take through the real alignment path, then the studio UI.
            model.setLoop(nil)
            await model.studio.debugRecordSynthetic(seconds: 3, burstAt: 1)
            if let take = model.selectedSong?.takes.last,
               let url = model.manager.takeURLs(for: model.selectedSong!)[take.id] {
                report(String(format: "take %@ %.3f–%.3f s burst at %.3f s", take.name, take.start, take.end,
                              DebugAutomation.firstOnset(url) ?? -1))
            } else {
                report("FAIL no take")
            }
            model.showGuitarPanel = true
            model.studio.refreshDevices()
            try? await Task.sleep(for: .seconds(1.0))
            snapshot(dir, "5-studio", window: String(localized: "Guitar", bundle: .module))
            NSApp.windows.first { $0.title == String(localized: "Guitar", bundle: .module) }?.close()
            NSApp.appearance = NSAppearance(named: .darkAqua)
            try? await Task.sleep(for: .seconds(1.0))
            snapshot(dir, "3-mixer-dark")
            NSApp.appearance = NSAppearance(named: .aqua)
            try? await Task.sleep(for: .seconds(0.4))
            snapshot(dir, "4-mixer-light")
            report(String(format: "rate=%.2f pitch=%.0f loop=%@ preset=%@ waveform=%d",
                          model.practice.rate, model.practice.pitchSemitones,
                          model.loop.map { "\($0.start)-\($0.end)" } ?? "none",
                          model.mixer.flatMap(PracticePreset.matching)?.rawValue ?? "custom", model.waveform.count))
            model.stopPlayback()
            model.studio.finishSession()
            model.showGuitarPanel = false
            model.sidebarSelection = .statistics
            try? await Task.sleep(for: .seconds(1.0))
            snapshot(dir, "6-statistics")
            report(String(format: "stats week=%.0fs streak=%d top=%d", model.studio.stats.thisWeekSeconds,
                          model.studio.stats.streakDays, model.studio.stats.topSongs.count))
            try? await Task.sleep(for: .seconds(0.6))  // let the debounced mixer save land
            report("done")
            NSApp.terminate(nil)
        }
    }

    /// First time (s) a take file rises above silence.
    static func firstOnset(_ url: URL) -> Double? {
        guard let file = try? AVAudioFile(forReading: url),
              let b = AVAudioPCMBuffer(pcmFormat: file.processingFormat, frameCapacity: AVAudioFrameCount(file.length)),
              (try? file.read(into: b)) != nil else { return nil }
        let x = b.floatChannelData![0]
        for i in 0..<Int(b.frameLength) where abs(x[i]) > 0.05 { return Double(i) / file.processingFormat.sampleRate }
        return nil
    }

    static func snapshot(_ dir: URL, _ name: String, window title: String? = nil) {
        guard let window = NSApp.windows.first(where: {
                  $0.isVisible && $0.contentView != nil && (title == nil || $0.title == title)
                      && (title != "" || $0.isSheet) }),
              let view = window.contentView else { return }
        // Force a full redraw so appearance changes reach layer-backed scroll views.
        view.needsDisplay = true
        window.displayIfNeeded()
        guard let rep = view.bitmapImageRepForCachingDisplay(in: view.bounds) else { return }
        view.cacheDisplay(in: view.bounds, to: rep)
        try? rep.representation(using: .png, properties: [:])?.write(to: dir.appendingPathComponent("\(name).png"))
    }
}
#endif
