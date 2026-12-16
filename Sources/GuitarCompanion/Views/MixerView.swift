import GuitarCompanionCore
import SwiftUI

struct MixerView: View {
    @Environment(AppModel.self) private var model
    private let expandedState = State(initialValue: true)
    let song: Song
    // Explicit `State` wrappers instead of the `@State` macro (Xcode-only plugin).
    private let renamingState = State<SavedMix?>(initialValue: nil)
    private let draftState = State<String>(initialValue: "")

    var body: some View {
        if let mixer = model.mixer {
            VStack(alignment: .leading, spacing: 12) {
                HStack {
                    Button { expandedState.wrappedValue.toggle() } label: {
                        HStack(spacing: 8) {
                            Image(systemName: expandedState.wrappedValue ? "chevron.down" : "chevron.right")
                                .font(.caption.weight(.bold)).frame(width: 12)
                            Label(String(localized: "Mixer", bundle: .appStrings), systemImage: "slider.vertical.3")
                        }
                        .font(.title3.weight(.semibold))
                    }
                    .buttonStyle(.plain)
                    Spacer()
                    mixMenu(mixer)
                }
                if expandedState.wrappedValue {
                    if mixer.stems.contains(.vocals) {
                        ViewThatFits(in: .horizontal) {
                            HStack(spacing: 20) { levelingControls(mixer) }
                            VStack(alignment: .leading, spacing: 8) { levelingControls(mixer) }
                        }
                        .toggleStyle(.switch).controlSize(.small)
                        .disabled(model.studio.isRecording)
                    }
                    ForEach(mixer.practiceOrder, id: \.self) { kind in
                        ChannelStrip(kind: kind, channel: mixer[kind], silenced: mixer.effectiveGain(for: kind) == 0)
                    }
                }
            }
            .padding(16)
            .background(Theme.panel, in: RoundedRectangle(cornerRadius: Theme.corner))
            .onAppear { if model.focusMode { expandedState.wrappedValue = false } }
            .alert(String(localized: "Rename Mix", bundle: .appStrings),
                   isPresented: Binding(get: { renamingState.wrappedValue != nil },
                                        set: { if !$0 { renamingState.wrappedValue = nil } })) {
                TextField(String(localized: "Name", bundle: .appStrings), text: draftState.projectedValue)
                Button(String(localized: "Rename", bundle: .appStrings)) {
                    if let mix = renamingState.wrappedValue { model.rename(mix, to: draftState.wrappedValue, in: song) }
                }
                Button(String(localized: "Cancel", bundle: .appStrings), role: .cancel) {}
            }
        }
    }

    @ViewBuilder private func levelingControls(_ mixer: MixerState) -> some View {
        if mixer.stems.count > 1 {
            HStack(spacing: 8) {
                Toggle(String(localized: "Steady music during vocals", bundle: .appStrings),
                       isOn: Binding(get: { mixer.stabilizeBacking }, set: { on in
                           model.updateMixer { $0.stabilizeBacking = on }
                       }))
                if model.backingTask != nil { ProgressView().controlSize(.small) }
            }
            .help(String(localized: "Gently lifts the backing when it dips during singing. Applies to playback, Backing Track and Current Mix exports.", bundle: .appStrings))
        }
        HStack(spacing: 8) {
            Toggle(String(localized: "Even out vocal volume", bundle: .appStrings),
                   isOn: Binding(get: { mixer.vocalLeveling }, set: { model.setVocalLeveling($0) }))
            if model.isLevelingVocals { ProgressView().controlSize(.small) }
        }
        .help(String(localized: "Raises quiet vocal phrases and tames loud ones while you listen. The stem file is not changed.", bundle: .appStrings))
    }

    private func mixMenu(_ mixer: MixerState) -> some View {
        let savedMatch = song.mixes.first { mixer.applying($0) == mixer }
        return Menu {
            Section(String(localized: "Presets", bundle: .appStrings)) {
                ForEach(PracticePreset.allCases, id: \.self) { preset in
                    let missing = preset.missingStems(in: mixer.stems)
                    Button {
                        model.applyPreset(preset)
                    } label: {
                        if PracticePreset.matching(mixer) == preset {
                            Label(preset.localizedName, systemImage: "checkmark")
                        } else {
                            Text(preset.localizedName)
                        }
                    }
                    .disabled(!missing.isEmpty)
                    .help(missing.isEmpty ? "" : String(format: String(localized: "Needs a %@ stem. Separate this song with 6 stems.", bundle: .appStrings),
                                                        missing.map(\.localizedName).joined(separator: " + ")))
                }
                if !mixer.stems.contains(.guitar) {
                    Text("Guitar presets need 6-stem separation", bundle: .appStrings)
                }
            }
            Section(String(localized: "My Mixes", bundle: .appStrings)) {
                ForEach(song.mixes) { mix in
                    Button {
                        model.apply(mix)
                    } label: {
                        if savedMatch?.id == mix.id { Label(mix.name, systemImage: "checkmark") } else { Text(mix.name) }
                    }
                }
                Button(String(localized: "Save Current Mix", bundle: .appStrings)) { model.saveCurrentMix() }
                if !song.mixes.isEmpty {
                    Menu(String(localized: "Manage", bundle: .appStrings)) {
                        ForEach(song.mixes) { mix in
                            Menu(mix.name) {
                                Button(String(localized: "Rename…", bundle: .appStrings)) {
                                    draftState.wrappedValue = mix.name
                                    renamingState.wrappedValue = mix
                                }
                                Button(String(localized: "Delete", bundle: .appStrings), role: .destructive) { model.delete(mix, in: song) }
                            }
                        }
                    }
                }
            }
        } label: {
            Text(PracticePreset.matching(mixer)?.localizedName ?? savedMatch?.name
                 ?? String(localized: "Custom Mix", bundle: .appStrings))
        }
        .fixedSize()
    }
}

struct ChannelStrip: View {
    @Environment(AppModel.self) private var model
    let kind: StemKind
    let channel: ChannelState
    let silenced: Bool

    var body: some View {
        HStack(spacing: 10) {
            Image(systemName: Theme.symbol(for: kind))
                .frame(width: 24).foregroundStyle(Theme.color(for: kind))
            Text(kind.localizedName).font(.body.weight(.medium))
                .lineLimit(1).frame(width: 88, alignment: .leading)
            ChannelButton(title: "M", isOn: binding(\.isMuted), color: .orange,
                          help: String(localized: "Mute", bundle: .appStrings),
                          accessibility: String(localized: "Mute \(kind.localizedName)", bundle: .appStrings))
            ChannelButton(title: "S", isOn: binding(\.isSoloed), color: .yellow,
                          help: String(localized: "Solo", bundle: .appStrings),
                          accessibility: String(localized: "Solo \(kind.localizedName)", bundle: .appStrings))
            VStack(spacing: 2) {
                Slider(value: binding(\.volume), in: 0...MixerState.maxVolume)
                    .frame(minWidth: 90, maxWidth: .infinity)
                    .accessibilityLabel(Text("\(kind.localizedName) volume", bundle: .appStrings))
                TimelineView(.animation(minimumInterval: 1.0 / 20, paused: !model.isPlaying || silenced)) { _ in
                    let level = silenced || !model.isPlaying ? 0 : model.player.meterLevel(for: kind)
                    GeometryReader { geo in
                        Capsule().fill(Color.secondary.opacity(0.13))
                            .overlay(alignment: .leading) {
                                Capsule().fill(level >= 1 ? Color.orange : Theme.ink)
                                    .frame(width: geo.size.width * CGFloat(level))
                            }
                    }
                    .frame(height: 4)
                    .accessibilityHidden(true)
                }
            }
            .layoutPriority(1)
            Text(decibels).monospacedDigit().font(.caption).foregroundStyle(.secondary)
                .lineLimit(1).frame(width: 58, alignment: .trailing)
            Image(systemName: "dial.low").foregroundStyle(.tertiary).font(.caption)
                .help(String(localized: "Pan", bundle: .appStrings))
            Slider(value: binding(\.pan), in: -1...1)
                .frame(width: 64)
                .help(String(localized: "Pan", bundle: .appStrings))
                .accessibilityLabel(Text("\(kind.localizedName) pan", bundle: .appStrings))
        }
        .background(channel.isMuted ? Color.orange.opacity(0.08) : Color.clear, in: RoundedRectangle(cornerRadius: 6))
        .animation(.easeOut(duration: 0.15), value: silenced)
        .padding(.vertical, 1)
    }

    private var decibels: String {
        channel.volume <= 0.0001 ? "−∞ dB" : String(format: "%+.1f dB", 20 * log10(channel.volume))
    }

    private func binding<Value>(_ keyPath: WritableKeyPath<ChannelState, Value>) -> Binding<Value> {
        Binding(get: { channel[keyPath: keyPath] },
                set: { newValue in model.updateMixer { $0[kind][keyPath: keyPath] = newValue } })
    }
}

/// Compact mute/solo toggle with a clear on-state, sized for quick clicking.
struct ChannelButton: View {
    let title: String
    @Binding var isOn: Bool
    let color: Color
    let help: String
    let accessibility: String

    var body: some View {
        Button { isOn.toggle() } label: {
            Text(title)
                .font(.system(size: 14, weight: .bold, design: .rounded))
                .frame(width: 34, height: 30)
                .foregroundStyle(isOn ? Color.black : Color.secondary)
                .background(RoundedRectangle(cornerRadius: 5).fill(isOn ? color : Color.secondary.opacity(0.15)))
                .overlay(RoundedRectangle(cornerRadius: 5).strokeBorder(Color.secondary.opacity(isOn ? 0 : 0.3)))
        }
        .buttonStyle(.plain)
        .help(help)
        .accessibilityLabel(Text(accessibility))
        .accessibilityAddTraits(isOn ? .isSelected : [])
    }
}

struct TransportBar: View {
    @Environment(AppModel.self) private var model
    // Explicit `State` wrapper instead of the `@State` macro (Xcode-only plugin).
    private let scrubbingState = State<Double?>(initialValue: nil)
    private var scrubbing: Double? {
        get { scrubbingState.wrappedValue }
        nonmutating set { scrubbingState.wrappedValue = newValue }
    }

    var body: some View {
        HStack(spacing: 16) {
            Button { model.togglePlayback() } label: {
                Image(systemName: model.isPlaying ? "pause.fill" : "play.fill").font(.title2).frame(width: 28)
            }
            .buttonStyle(.borderless)
            .accessibilityLabel(Text(model.isPlaying ? "Pause" : "Play", bundle: .appStrings))
            Button { model.stopPlayback() } label: { Image(systemName: "stop.fill").font(.title3) }
                .buttonStyle(.borderless)
                .accessibilityLabel(Text("Stop", bundle: .appStrings))
            Button { Task { await model.studio.toggleRecording() } } label: {
                Image(systemName: model.studio.isRecording ? "record.circle.fill" : "record.circle").font(.title3)
                    .foregroundStyle(model.studio.isRecording ? AnyShapeStyle(.red) : AnyShapeStyle(.secondary))
                    .symbolEffect(.pulse, isActive: model.studio.isRecording)
            }
            .buttonStyle(.borderless)
            .disabled(!model.studio.isRecording && model.studio.recordingBlockReason != nil)
            .help(model.studio.recordingBlockReason ?? String(localized: "Record a take (R)", bundle: .appStrings))
            .accessibilityLabel(Text(model.studio.isRecording ? "Stop Recording" : "Record", bundle: .appStrings))

            if model.studio.isInputOn && !model.studio.isRecording {
                Button { Task { await model.studio.setInput(false) } } label: {
                    Label(String(localized: "Input on", bundle: .appStrings), systemImage: "mic.fill")
                        .foregroundStyle(.orange)
                }
                .fixedSize()
                .help(String(localized: "Turn off guitar input and monitoring", bundle: .appStrings))
                .accessibilityLabel(Text("Turn off guitar input and monitoring", bundle: .appStrings))
            }

            TimelineView(.periodic(from: .now, by: 1.0 / 20)) { _ in
                let duration = model.player.duration
                let current = scrubbing ?? model.player.currentTime
                HStack(spacing: 10) {
                    Text(TimeFormatting.clock(current)).monospacedDigit().frame(width: 52, alignment: .trailing)
                    Slider(value: Binding(get: { current }, set: { scrubbing = $0 }),
                           in: 0...max(duration, 0.1)) { editing in
                        if !editing, let target = scrubbing {
                            model.seek(to: target)
                            scrubbing = nil
                        }
                    }
                    .frame(minWidth: 120, maxWidth: .infinity)
                    .accessibilityLabel(Text("Playback position", bundle: .appStrings))
                    Text(TimeFormatting.clock(duration)).monospacedDigit().frame(width: 52, alignment: .leading)
                }
                .font(.callout).foregroundStyle(.secondary)
            }
            .frame(maxWidth: .infinity)
            .layoutPriority(1)

            HStack(spacing: 6) {
                Image(systemName: "speaker.wave.2.fill").foregroundStyle(.secondary)
                Slider(value: Binding(get: { Double(model.mixer?.masterVolume ?? 1) },
                                      set: { value in model.updateMixer { $0.masterVolume = Float(value) } }),
                       in: 0...1)
                    .frame(width: 100)
                    .accessibilityLabel(Text("Master volume", bundle: .appStrings))
            }
            .fixedSize()
            Text(String(format: "%.2f×", model.practice.rate)).font(.caption.monospacedDigit())
                .foregroundStyle(model.practice.rate == 1 ? AnyShapeStyle(.tertiary) : AnyShapeStyle(Theme.accent))
                .help(String(localized: "Playback speed", bundle: .appStrings))
                .fixedSize()
        }
        .padding(.horizontal, 18).padding(.vertical, 12)
        .background(Theme.panel)
        .safeAreaInset(edge: .top, spacing: 0) {
            if let reason = model.studio.recordingBlockReason {
                HStack {
                    Label(reason, systemImage: "record.circle")
                    Spacer()
                    if model.loop != nil {
                        Button(String(localized: "Clear Loop", bundle: .appStrings)) { model.setLoop(nil) }
                    }
                }
                .font(.callout)
                .padding(.horizontal, 18).padding(.vertical, 6)
                .background(Theme.panel)
            }
        }
        .overlay(alignment: .top) { Divider() }
    }
}

struct SettingsView: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        @Bindable var language = Bundle.appLanguage
        @Bindable var appearance = model.appearance
        Form {
            Section {
                Picker(String(localized: "App language", bundle: .appStrings), selection: $language.selection) {
                    Text("Automatic (system language)", bundle: .appStrings).tag(LanguageSettings.Language.automatic)
                    Text(verbatim: "Ελληνικά").tag(LanguageSettings.Language.greek)
                    Text(verbatim: "English").tag(LanguageSettings.Language.english)
                }
                .pickerStyle(.menu)
                Picker(String(localized: "Appearance", bundle: .appStrings), selection: $appearance.selection) {
                    Text("System", bundle: .appStrings).tag(AppearanceSettings.Mode.system)
                    Text("Light", bundle: .appStrings).tag(AppearanceSettings.Mode.light)
                    Text("Dark", bundle: .appStrings).tag(AppearanceSettings.Mode.dark)
                }
                .pickerStyle(.segmented)
            }
            Section(String(localized: "AI Engine", bundle: .appStrings)) {
                WorkerStatusView()
                LabeledContent(String(localized: "Models folder", bundle: .appStrings)) {
                    Button(model.paths.models.path) { NSWorkspace.shared.open(model.paths.models) }.buttonStyle(.link)
                }
                ForEach(model.models) { m in
                    LabeledContent(m.displayName) {
                        Text(m.isInstalled ? String(localized: "Installed", bundle: .appStrings)
                                           : String(localized: "Not downloaded", bundle: .appStrings))
                    }
                }
            }
            Section(String(localized: "Library", bundle: .appStrings)) {
                LabeledContent(String(localized: "Library folder", bundle: .appStrings)) {
                    Button(model.paths.root.path) { NSWorkspace.shared.open(model.paths.root) }.buttonStyle(.link)
                }
                Button(String(localized: "Show Worker Log", bundle: .appStrings)) { model.revealWorkerLog() }
            }
            Section(String(localized: "Privacy", bundle: .appStrings)) {
                Text("All audio processing happens on this Mac. No analytics or telemetry are collected. Network access is used for model downloads, web imports and optional lyrics searches on LRCLIB.", bundle: .appStrings)
                    .font(.callout).foregroundStyle(.secondary)
            }
        }
        .formStyle(.grouped)
        .frame(width: 520)
        .padding()
    }
}
