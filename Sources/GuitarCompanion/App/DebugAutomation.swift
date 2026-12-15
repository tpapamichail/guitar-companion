#if DEBUG
import AppKit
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
            if let mode = defaults.string(forKey: "GCDebugMode").flatMap(SeparationMode.init(rawValue:)) {
                model.mode = mode
                if let tier = model.selection.availableTiers(for: mode).first { model.quality = tier }
            }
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
            try? await Task.sleep(for: .seconds(0.6))  // let the debounced mixer save land
            report("done")
            NSApp.terminate(nil)
        }
    }

    static func snapshot(_ dir: URL, _ name: String) {
        guard let window = NSApp.windows.first(where: { $0.isVisible && $0.contentView != nil }),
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
