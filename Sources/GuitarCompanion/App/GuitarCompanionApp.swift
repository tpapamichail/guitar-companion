import AppKit
import GuitarCompanionCore
import SwiftUI

// SwiftUI's locale affects Text, while String(localized:) also needs the
// selected resource bundle. All windows observe the same preference.
extension Bundle {
    @MainActor static let appLanguage = LanguageSettings(resources: .module)
    @MainActor static var appStrings: Bundle { appLanguage.strings }
}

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
                .background(PlaybackShortcuts())
                .environment(model)
                .environment(\.locale, Bundle.appLanguage.locale)
                .frame(minWidth: 1180, minHeight: 680)
                .tint(Theme.accent)
        }
        .defaultSize(width: 1320, height: 820)
        .commands { AppCommands(model: model) }

        Window(String(localized: "Guitar", bundle: .appStrings), id: GuitarPanel.windowID) {
            GuitarPanel()
                .background(PlaybackShortcuts())
                .environment(model)
                .environment(\.locale, Bundle.appLanguage.locale)
                .frame(minWidth: 380, idealWidth: 400, minHeight: 560, idealHeight: 780)
                .tint(Theme.accent)
        }
        .defaultSize(width: 400, height: 780)
        .windowResizability(.contentMinSize)

        Settings {
            SettingsView()
                .environment(model)
                .environment(\.locale, Bundle.appLanguage.locale)
                .tint(Theme.accent)
        }
    }
}

/// Give the playback menu first chance at shortcuts, even when the
/// library list has focus. Restrict the monitor to its own player window.
private struct PlaybackShortcuts: NSViewRepresentable {
    final class Coordinator {
        var monitor: Any?
    }

    func makeCoordinator() -> Coordinator { Coordinator() }

    func makeNSView(context: Context) -> NSView {
        let view = NSView()
        context.coordinator.monitor = NSEvent.addLocalMonitorForEvents(matching: .keyDown) { [weak view] event in
            guard let window = view?.window, event.window === window, window.isKeyWindow,
                  window.attachedSheet == nil, NSApp.modalWindow == nil,
                  !(window.firstResponder is NSText),
                  let key = event.charactersIgnoringModifiers?.lowercased(), !key.isEmpty,
                  let menu = NSApp.mainMenu?.item(withTitle: AppCommands.playbackTitle)?.submenu,
                  menu.items.contains(where: { $0.keyEquivalent.lowercased() == key }) else { return event }

            let modifiers = event.modifierFlags.intersection([.command, .option, .shift, .control])
            if key == " ", modifiers.isEmpty, event.isARepeat { return nil }

            // SwiftUI defers applying changes to disabled items until the menu opens.
            menu.delegate?.menuNeedsUpdate?(menu)
            menu.update()
            return menu.performKeyEquivalent(with: event) ? nil : event
        }
        return view
    }

    func updateNSView(_ nsView: NSView, context: Context) {}

    static func dismantleNSView(_ nsView: NSView, coordinator: Coordinator) {
        if let monitor = coordinator.monitor { NSEvent.removeMonitor(monitor) }
    }
}

struct AppCommands: Commands {
    let model: AppModel

    static var playbackTitle: String { String(localized: "Playback", bundle: .appStrings) }

    var body: some Commands {
        CommandGroup(after: .newItem) {
            Button(String(localized: "Import Audio…", bundle: .appStrings)) { model.isImporting = true }
                .keyboardShortcut("o")
            Button(String(localized: "Import from Web Address…", bundle: .appStrings)) { model.isURLImportPresented = true }
                .keyboardShortcut("o", modifiers: [.command, .shift])
        }
        CommandMenu(Self.playbackTitle) {
            Button(String(localized: "Play / Pause", bundle: .appStrings)) { model.togglePlayback() }
                .keyboardShortcut(.space, modifiers: [])
                .disabled(model.loadedSongID == nil)
            Button(String(localized: "Stop", bundle: .appStrings)) { model.stopPlayback() }
                .keyboardShortcut(".")
                .disabled(model.loadedSongID == nil)
            Divider()
            Button(String(localized: "Back 5 Seconds", bundle: .appStrings)) {
                model.seek(to: model.player.currentTime - 5)
            }
            .keyboardShortcut(.leftArrow, modifiers: [])
            .disabled(model.loadedSongID == nil)
            Button(String(localized: "Forward 5 Seconds", bundle: .appStrings)) {
                model.seek(to: model.player.currentTime + 5)
            }
            .keyboardShortcut(.rightArrow, modifiers: [])
            .disabled(model.loadedSongID == nil)
            Divider()
            Button(String(localized: "Set Loop Start", bundle: .appStrings)) { model.markLoopStart() }
                .keyboardShortcut("[", modifiers: [])
                .disabled(model.loadedSongID == nil)
            Button(String(localized: "Set Loop End", bundle: .appStrings)) { model.markLoopEnd() }
                .keyboardShortcut("]", modifiers: [])
                .disabled(model.loadedSongID == nil)
            Button(String(localized: "Clear Loop", bundle: .appStrings)) { model.setLoop(nil) }
                .keyboardShortcut("\\", modifiers: [])
                .disabled(model.loop == nil)
            Divider()
            Button(String(localized: "Slower", bundle: .appStrings)) { model.setRate(model.practice.rate - 0.05) }
                .keyboardShortcut("-", modifiers: [])
                .disabled(model.loadedSongID == nil)
            Button(String(localized: "Faster", bundle: .appStrings)) { model.setRate(model.practice.rate + 0.05) }
                .keyboardShortcut("=", modifiers: [])
                .disabled(model.loadedSongID == nil)
            Divider()
            Button(String(localized: "Metronome On/Off", bundle: .appStrings)) { model.setMetronome(!model.practice.metronome) }
                .keyboardShortcut("k", modifiers: [])
                .disabled(model.analysis == nil)
            Button(String(localized: "Tap Tempo", bundle: .appStrings)) { model.tap() }
                .keyboardShortcut("t", modifiers: [])
                .disabled(model.analysis == nil)
            Button(String(localized: "Set Beat 1 at Playhead", bundle: .appStrings)) { model.setBeatOneAtPlayhead() }
                .keyboardShortcut("b", modifiers: [])
                .disabled(model.analysis == nil)
            Divider()
            Button(model.studio.isRecording ? String(localized: "Stop Recording", bundle: .appStrings)
                                            : String(localized: "Record", bundle: .appStrings)) {
                Task { await model.studio.toggleRecording() }
            }
            .keyboardShortcut("r", modifiers: [])
            .disabled(!model.studio.isRecording && model.studio.recordingBlockReason != nil)
            Button(model.focusMode ? String(localized: "Show Library", bundle: .appStrings)
                                   : String(localized: "Focus Mode", bundle: .appStrings)) {
                model.focusMode.toggle()
            }
            .keyboardShortcut("f", modifiers: [.command, .shift])
            .disabled(!model.focusMode && (model.loadedSongID == nil || model.loadedSongID != model.selectedSongID || model.showStatistics))
            Button(String(localized: "Show Guitar Panel", bundle: .appStrings)) { model.showGuitarPanel.toggle() }
                .keyboardShortcut("g", modifiers: [.command, .shift])
        }
    }
}
