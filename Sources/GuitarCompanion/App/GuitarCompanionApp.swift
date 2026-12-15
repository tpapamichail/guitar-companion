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
                .frame(minWidth: 980, minHeight: 620)
                .tint(Theme.accent)
        }
        .defaultSize(width: 1320, height: 820)
        .commands { AppCommands(model: model) }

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
        }
    }
}
