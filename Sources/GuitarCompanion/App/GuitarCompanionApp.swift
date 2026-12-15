import AppKit
import GuitarCompanionCore
import SwiftUI

@main
struct GuitarCompanionApp: App {
    // A plain constant: the App value is created once, and the `@State` macro
    // is unavailable without Xcode (see docs/ARCHITECTURE.md, Toolchain notes).
    private let model = AppModel()

    init() {
        // Needed when launched as a bare SwiftPM executable (e.g. `swift run`).
        NSApplication.shared.setActivationPolicy(.regular)
    }

    var body: some Scene {
        WindowGroup {
            RootView()
                .environment(model)
                .frame(minWidth: 1180, minHeight: 680)
                .tint(Theme.accent)
        }
        .defaultSize(width: 1320, height: 820)
        .commands { AppCommands(model: model) }

        Window(String(localized: "Guitar", bundle: .module), id: GuitarPanel.windowID) {
            GuitarPanel()
                .environment(model)
                .frame(minWidth: 380, idealWidth: 400, minHeight: 560, idealHeight: 780)
                .tint(Theme.accent)
        }
        .defaultSize(width: 400, height: 780)
        .windowResizability(.contentMinSize)

        Settings {
            SettingsView().environment(model).tint(Theme.accent)
        }
    }
}

struct AppCommands: Commands {
    let model: AppModel

    var body: some Commands {
        CommandGroup(after: .newItem) {
            Button(String(localized: "Import Audio…", bundle: .module)) { model.isImporting = true }
                .keyboardShortcut("o")
            Button(String(localized: "Import from Web Address…", bundle: .module)) { model.isURLImportPresented = true }
                .keyboardShortcut("o", modifiers: [.command, .shift])
        }
        CommandMenu(String(localized: "Playback", bundle: .module)) {
            Button(String(localized: "Play / Pause", bundle: .module)) { model.togglePlayback() }
                .keyboardShortcut(.space, modifiers: [])
                .disabled(model.loadedSongID == nil)
            Button(String(localized: "Stop", bundle: .module)) { model.stopPlayback() }
                .keyboardShortcut(".")
                .disabled(model.loadedSongID == nil)
            Divider()
            Button(String(localized: "Back 5 Seconds", bundle: .module)) {
                model.seek(to: model.player.currentTime - 5)
            }
            .keyboardShortcut(.leftArrow, modifiers: [])
            .disabled(model.loadedSongID == nil)
            Button(String(localized: "Forward 5 Seconds", bundle: .module)) {
                model.seek(to: model.player.currentTime + 5)
            }
            .keyboardShortcut(.rightArrow, modifiers: [])
            .disabled(model.loadedSongID == nil)
            Divider()
            Button(String(localized: "Set Loop Start", bundle: .module)) { model.markLoopStart() }
                .keyboardShortcut("[", modifiers: [])
                .disabled(model.loadedSongID == nil)
            Button(String(localized: "Set Loop End", bundle: .module)) { model.markLoopEnd() }
                .keyboardShortcut("]", modifiers: [])
                .disabled(model.loadedSongID == nil)
            Button(String(localized: "Clear Loop", bundle: .module)) { model.setLoop(nil) }
                .keyboardShortcut("\\", modifiers: [])
                .disabled(model.loop == nil)
            Divider()
            Button(String(localized: "Slower", bundle: .module)) { model.setRate(model.practice.rate - 0.05) }
                .keyboardShortcut("-", modifiers: [])
                .disabled(model.loadedSongID == nil)
            Button(String(localized: "Faster", bundle: .module)) { model.setRate(model.practice.rate + 0.05) }
                .keyboardShortcut("=", modifiers: [])
                .disabled(model.loadedSongID == nil)
            Divider()
            Button(String(localized: "Metronome On/Off", bundle: .module)) { model.setMetronome(!model.practice.metronome) }
                .keyboardShortcut("k", modifiers: [])
                .disabled(model.analysis == nil)
            Button(String(localized: "Tap Tempo", bundle: .module)) { model.tap() }
                .keyboardShortcut("t", modifiers: [])
                .disabled(model.analysis == nil)
            Button(String(localized: "Set Beat 1 at Playhead", bundle: .module)) { model.setBeatOneAtPlayhead() }
                .keyboardShortcut("b", modifiers: [])
                .disabled(model.analysis == nil)
            Divider()
            Button(model.studio.isRecording ? String(localized: "Stop Recording", bundle: .module)
                                            : String(localized: "Record", bundle: .module)) {
                Task { await model.studio.toggleRecording() }
            }
            .keyboardShortcut("r", modifiers: [])
            .disabled(!model.studio.isRecording && model.studio.recordingBlockReason != nil)
            Button(model.focusMode ? String(localized: "Show Library", bundle: .module)
                                   : String(localized: "Focus Mode", bundle: .module)) {
                model.focusMode.toggle()
            }
            .keyboardShortcut("f", modifiers: [.command, .shift])
            .disabled(!model.focusMode && (model.loadedSongID == nil || model.loadedSongID != model.selectedSongID || model.showStatistics))
            Button(String(localized: "Show Guitar Panel", bundle: .module)) { model.showGuitarPanel.toggle() }
                .keyboardShortcut("g", modifiers: [.command, .shift])
        }
    }
}
