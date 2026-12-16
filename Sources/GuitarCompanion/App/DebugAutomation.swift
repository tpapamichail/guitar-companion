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
        if let root = libraryRoot, let fixture = defaults.string(forKey: "GCDebugShortcutTest") {
            Task {
                let failures = await checkShortcuts(model, fixture: URL(fileURLWithPath: fixture))
                try? failures.joined(separator: "\n").write(to: root.appendingPathComponent("shortcuts.txt"),
                                                           atomically: true, encoding: .utf8)
                NSApp.terminate(nil)
            }
            return
        }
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
            snapshot(dir, "5-studio", window: String(localized: "Guitar", bundle: .appStrings))
            NSApp.windows.first { $0.title == String(localized: "Guitar", bundle: .appStrings) }?.close()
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

    /// Exercise the actual menu and responder chain without opening Playback
    /// first. The silent fixture doubles as a stem so this needs no GPU.
    private static func checkShortcuts(_ model: AppModel, fixture: URL) async -> [String] {
        try? await Task.sleep(for: .seconds(1))
        guard let window = NSApp.windows.first(where: { $0.isVisible }) else { return ["No window"] }
        NSApp.activate(ignoringOtherApps: true)
        window.makeKeyAndOrderFront(nil)
        // Two separate library entries let us exercise both blank and populated rows.
        await model.importFiles([fixture, fixture])
        guard var song = model.selectedSong else { return ["Import failed"] }
        song.stems = [.instrumental: song.sourceFileName]
        model.save(song)
        model.loadPlayer(for: song)
        for _ in 0..<50 where model.analysis == nil { try? await Task.sleep(for: .milliseconds(100)) }
        guard model.loadedSongID == song.id, model.analysis != nil else { return ["Load or analysis failed"] }

        @MainActor func press(_ key: String, _ code: UInt16,
                              modifiers: NSEvent.ModifierFlags = [], repeating: Bool = false) async {
            for type in [NSEvent.EventType.keyDown, .keyUp] {
                let event = NSEvent.keyEvent(with: type, location: .zero, modifierFlags: modifiers,
                    timestamp: ProcessInfo.processInfo.systemUptime, windowNumber: window.windowNumber,
                    context: nil, characters: key, charactersIgnoringModifiers: key, isARepeat: repeating, keyCode: code)!
                NSApp.sendEvent(event)
            }
            try? await Task.sleep(for: .milliseconds(300))
        }

        // Let SwiftUI apply the song selection before sending the first key.
        try? await Task.sleep(for: .milliseconds(100))
        var failures: [String] = []
        model.seek(to: 2)
        await press(" ", 49)
        if !model.isPlaying || model.player.currentTime <= 2 { failures.append("Space did not start playback") }
        await press(" ", 49, repeating: true)
        if !model.isPlaying { failures.append("Holding Space toggled playback again") }
        await press(" ", 49)
        let paused = model.player.currentTime
        if model.isPlaying || paused <= 2 { failures.append("Space did not pause in place") }
        await press(" ", 49)
        if !model.isPlaying || model.player.currentTime <= paused { failures.append("Space did not resume") }
        await press(".", 47, modifiers: .command)
        if model.isPlaying || model.player.currentTime != 0 { failures.append("Command-period did not stop") }
        await press("\u{f703}", 124, modifiers: [.numericPad, .function])
        if model.player.currentTime != 5 { failures.append("Right arrow did not seek forward") }
        await press("\u{f702}", 123, modifiers: [.numericPad, .function])
        if model.player.currentTime != 0 { failures.append("Left arrow did not seek back") }
        await press("-", 27)
        if model.practice.rate >= 1 { failures.append("Speed shortcut inactive") }
        await press("[", 33)
        if model.loop == nil { failures.append("Loop start inactive") }
        await press("\\", 42)
        if model.loop != nil { failures.append("Clear loop inactive") }
        await press("k", 40)
        if !model.practice.metronome { failures.append("Metronome shortcut inactive") }

        let field = NSTextField(frame: NSRect(x: 0, y: 0, width: 120, height: 24))
        window.contentView?.addSubview(field)
        guard window.makeFirstResponder(field) else { return failures + ["Cannot focus text field"] }
        await press(" ", 49)
        await press("k", 40)
        if field.stringValue != " k" || model.isPlaying || !model.practice.metronome {
            failures.append("Playback shortcuts interfered with typing")
        }
        window.makeFirstResponder(nil)
        field.removeFromSuperview()

        failures += await checkSongList(model, in: window)
        model.unloadPlayer()
        try? await Task.sleep(for: .milliseconds(100))
        let rate = model.practice.rate
        await press("-", 27)
        if model.practice.rate != rate { failures.append("Speed shortcut still active after unload") }
        return failures
    }

    private static func checkSongList(_ model: AppModel, in window: NSWindow) async -> [String] {
        let songs = model.visibleSongs
        guard songs.count == 2, let row = songs.firstIndex(where: { $0.id == model.selectedSongID }),
              let content = window.contentView else { return ["Expected two songs and a selection"] }

        func findList(in view: NSView) -> NSTableView? {
            if let table = view as? NSTableView, table.numberOfRows == songs.count, table.selectedRow == row {
                return table
            }
            for child in view.subviews {
                if let list = findList(in: child) { return list }
            }
            return nil
        }
        guard let table = findList(in: content) else { return ["No selected song row"] }
        var failures: [String] = []
        let column = table.convert(table.bounds, to: nil)
        let sort = window.toolbar?.visibleItems?.first { $0.label == String(localized: "Sort", bundle: .appStrings) }
        if let button = sort?.view {
            let frame = button.convert(button.bounds, to: nil)
            if frame.minX < column.minX || frame.maxX > column.maxX {
                failures.append("Sort control overflows the song column")
            }
        } else {
            failures.append("Missing sort control")
        }

        @MainActor func click(at point: NSPoint) async {
            for type in [NSEvent.EventType.leftMouseDown, .leftMouseUp] {
                let click = NSEvent.mouseEvent(with: type, location: table.convert(point, to: nil), modifierFlags: [],
                    timestamp: ProcessInfo.processInfo.systemUptime, windowNumber: window.windowNumber,
                    context: nil, eventNumber: 1, clickCount: 1, pressure: 1)!
                NSApp.postEvent(click, atStart: false)
            }
            try? await Task.sleep(for: .milliseconds(300))
        }

        let songID = songs[row].id
        let blank = NSPoint(x: table.visibleRect.midX, y: table.rect(ofRow: 1).maxY + 24)
        guard table.visibleRect.contains(blank), table.row(at: blank) == -1 else { return ["No blank area"] }
        await click(at: blank)
        if model.selectedSongID != songID || table.selectedRow != row || model.loadedSongID != songID {
            failures.append("Clicking below the songs cleared the selection")
        }
        let other = 1 - row
        let otherID = songs[other].id
        await click(at: NSPoint(x: blank.x, y: table.rect(ofRow: other).midY))
        if model.selectedSongID != otherID || table.selectedRow != other {
            failures.append("Clicking another song did not change selection")
        }
        if model.selectedSongID == otherID {
            model.delete(songs[other])
            try? await Task.sleep(for: .milliseconds(300))
            if model.selectedSongID != nil { failures.append("Deleting the selected song left a selection") }
        }
        return failures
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
