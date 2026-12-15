import Charts
import GuitarCompanionCore
import SwiftUI

/// Window with the guitar input, tuner and effects.
struct GuitarPanel: View {
    static let windowID = "guitar"
    @Environment(AppModel.self) private var model

    var body: some View {
        let studio = model.studio
        Form {
            Section(String(localized: "Input", bundle: .module)) {
                Toggle(String(localized: "Guitar Input", bundle: .module), isOn: Binding(
                    get: { studio.isInputOn }, set: { on in Task { await studio.setInput(on) } }))
                Picker(String(localized: "Device", bundle: .module), selection: Binding(
                    get: { studio.settings.inputDeviceUID ?? "" },
                    set: { studio.settings.inputDeviceUID = $0.isEmpty ? nil : $0; studio.restartInput() })) {
                    Text("System Default", bundle: .module).tag("")
                    ForEach(studio.inputDevices) { Text($0.name).tag($0.uid) }
                }
                Picker(String(localized: "Channel", bundle: .module), selection: Binding(
                    get: { studio.settings.inputChannel },
                    set: { studio.settings.inputChannel = $0; studio.restartInput() })) {
                    ForEach(Array(channelCount(studio).enumerated()), id: \.offset) { index, _ in
                        Text("Input \(index + 1)", bundle: .module).tag(index)
                    }
                }
                Picker(String(localized: "Buffer", bundle: .module), selection: Binding(
                    get: { studio.settings.bufferFrames },
                    set: { studio.settings.bufferFrames = $0; studio.restartInput() })) {
                    ForEach([64, 128, 256, 512, 1024], id: \.self) { Text("\($0)").tag($0) }
                }
                if studio.isInputOn {
                    LabeledContent(String(localized: "Monitoring latency", bundle: .module)) {
                        Text(String(format: "%.1f ms", studio.latency * 1000)).monospacedDigit()
                    }
                    LevelMeter(peak: studio.inputPeak, clipping: studio.isClipping)
                }
            }

            Section(String(localized: "Tuner", bundle: .module)) {
                TunerView()
            }

            Section(String(localized: "Amp & Effects", bundle: .module)) {
                Picker(String(localized: "Preset", bundle: .module), selection: Binding<RigSettings.Preset?>(
                    get: { nil }, set: { preset in if let preset { applyPreset(preset, studio) } })) {
                    Text("Choose…", bundle: .module).tag(RigSettings.Preset?.none)
                    Text("Clean", bundle: .module).tag(RigSettings.Preset?.some(.clean))
                    Text("Crunch", bundle: .module).tag(RigSettings.Preset?.some(.crunch))
                    Text("Lead", bundle: .module).tag(RigSettings.Preset?.some(.lead))
                }
                Toggle(String(localized: "Monitor Guitar", bundle: .module), isOn: Binding(
                    get: { studio.settings.monitoring }, set: { studio.settings.monitoring = $0 }))
                knob(String(localized: "Gain", bundle: .module), \.inputGainDB, RigSettings.gainRange, unit: "dB")
                knob(String(localized: "Bass", bundle: .module), \.bass, RigSettings.toneRange, unit: "dB")
                knob(String(localized: "Mid", bundle: .module), \.mid, RigSettings.toneRange, unit: "dB")
                knob(String(localized: "Treble", bundle: .module), \.treble, RigSettings.toneRange, unit: "dB")
                knob(String(localized: "Drive", bundle: .module), \.drive, 0...1, unit: "%")
                knob(String(localized: "Delay", bundle: .module), \.delayMix, 0...1, unit: "%")
                if studio.settings.delayMix > 0 {
                    HStack(spacing: 10) {
                        Text("Delay time", bundle: .module).frame(width: 92, alignment: .leading)
                        Slider(value: Binding(get: { studio.settings.delayTime }, set: { studio.settings.delayTime = $0 }),
                               in: RigSettings.delayTimeRange)
                        Text(String(format: "%.0f ms", studio.settings.delayTime * 1000)).monospacedDigit()
                            .foregroundStyle(.secondary).frame(width: 52, alignment: .trailing)
                    }
                    knob(String(localized: "Feedback", bundle: .module), \.delayFeedback, 0...0.9, unit: "%")
                }
                knob(String(localized: "Reverb", bundle: .module), \.reverbMix, 0...1, unit: "%")
                knob(String(localized: "Volume", bundle: .module), \.outputVolume, 0...1, unit: "%")
            }

            Section(String(localized: "Audio Unit", bundle: .module)) {
                Picker(String(localized: "Effect", bundle: .module), selection: Binding(
                    get: { studio.settings.plugin }, set: { studio.loadPlugin($0) })) {
                    Text("None", bundle: .module).tag(PluginReference?.none)
                    ForEach(studio.plugins) { info in
                        Text("\(info.manufacturer) – \(info.name)").tag(PluginReference?.some(info.reference))
                    }
                }
                Button(String(localized: "Show Effect Interface", bundle: .module)) { studio.showPluginInterface() }
                    .disabled(studio.rig?.plugin == nil)
            }

            Section(String(localized: "Recording", bundle: .module)) {
                LabeledContent(String(localized: "Latency correction", bundle: .module)) {
                    Stepper(value: Binding(get: { studio.settings.latencyNudgeMS }, set: { studio.settings.latencyNudgeMS = $0 }),
                            in: -200...200, step: 1) {
                        Text(String(format: "%+.0f ms", studio.settings.latencyNudgeMS)).monospacedDigit()
                    }
                }
                Text("Measured input and output latency is compensated automatically. Increase the correction if takes sound late, decrease it if they sound early.", bundle: .module)
                    .font(.caption).foregroundStyle(.secondary)
            }
        }
        .formStyle(.grouped)
        .onAppear { studio.refreshDevices() }
    }

    private func channelCount(_ studio: StudioModel) -> [Int] {
        let device = studio.inputDevices.first { $0.uid == (studio.settings.inputDeviceUID ?? AudioDevices.defaultInputUID) }
        return Array(0..<max(1, device?.inputChannels ?? 1))
    }

    private func applyPreset(_ preset: RigSettings.Preset, _ studio: StudioModel) {
        var s = RigSettings.preset(preset)
        // Keep the hardware choices; replace only the sound.
        s.inputDeviceUID = studio.settings.inputDeviceUID
        s.inputChannel = studio.settings.inputChannel
        s.bufferFrames = studio.settings.bufferFrames
        s.latencyNudgeMS = studio.settings.latencyNudgeMS
        s.monitoring = studio.settings.monitoring
        s.plugin = studio.settings.plugin
        studio.settings = s
    }

    private func knob(_ title: String, _ key: WritableKeyPath<RigSettings, Float>, _ range: ClosedRange<Float>,
                      unit: String) -> some View {
        let studio = model.studio
        return HStack(spacing: 10) {
            Text(title).frame(width: 92, alignment: .leading)
            Slider(value: Binding(get: { studio.settings[keyPath: key] }, set: { studio.settings[keyPath: key] = $0 }),
                   in: range)
                .accessibilityLabel(Text(title))
            Text(unit == "%" ? String(format: "%.0f%%", studio.settings[keyPath: key] * 100)
                             : String(format: "%+.0f dB", studio.settings[keyPath: key]))
                .monospacedDigit().foregroundStyle(.secondary).frame(width: 52, alignment: .trailing)
        }
    }
}

struct LevelMeter: View {
    let peak: Float
    let clipping: Bool

    var body: some View {
        HStack(spacing: 8) {
            GeometryReader { geo in
                ZStack(alignment: .leading) {
                    Capsule().fill(.quaternary)
                    Capsule().fill(clipping ? AnyShapeStyle(.red) : AnyShapeStyle(Theme.accent))
                        .frame(width: geo.size.width * CGFloat(min(1, max(0, peak))))
                }
            }
            .frame(height: 6)
            Text(clipping ? String(localized: "Clipping", bundle: .module) : String(localized: "Level", bundle: .module))
                .font(.caption).foregroundStyle(clipping ? .red : .secondary)
                .frame(width: 60, alignment: .trailing)
        }
        .accessibilityElement(children: .combine)
    }
}

struct TunerView: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        let studio = model.studio
        VStack(spacing: 10) {
            if let reading = studio.tuning {
                let inTune = abs(reading.cents) < 5
                HStack(alignment: .firstTextBaseline, spacing: 4) {
                    Text(reading.noteName).font(.system(size: 48, weight: .semibold, design: .rounded))
                    Text("\(reading.octave)").font(.title3).foregroundStyle(.secondary)
                }
                .foregroundStyle(inTune ? Theme.accent : .primary)
                CentsGauge(cents: reading.cents)
                    .frame(height: 22)
                HStack {
                    Text(String(format: "%+.0f ¢", reading.cents)).monospacedDigit()
                    Spacer()
                    Text(String(format: "%.1f Hz", reading.frequency)).monospacedDigit()
                    Spacer()
                    Text("String \(reading.nearestStandardString)", bundle: .module)
                }
                .font(.caption).foregroundStyle(.secondary)
            } else {
                Text(studio.isInputOn ? String(localized: "Play a single string", bundle: .module)
                                      : String(localized: "Turn on the guitar input to tune", bundle: .module))
                    .foregroundStyle(.secondary)
                    .frame(maxWidth: .infinity, minHeight: 96)
            }
            Stepper(value: Binding(get: { model.studio.reference }, set: { model.studio.reference = $0 }),
                    in: 430...450, step: 1) {
                Text("A4 = \(Int(studio.reference)) Hz", bundle: .module).font(.caption)
            }
        }
        .frame(maxWidth: .infinity)
    }
}

/// Needle from −50 to +50 cents.
struct CentsGauge: View {
    let cents: Double

    var body: some View {
        GeometryReader { geo in
            let x = geo.size.width / 2 + CGFloat(max(-50, min(50, cents)) / 50) * geo.size.width / 2
            ZStack {
                Capsule().fill(.quaternary).frame(height: 4)
                Rectangle().fill(.secondary).frame(width: 1)
                Capsule().fill(abs(cents) < 5 ? AnyShapeStyle(Theme.accent) : AnyShapeStyle(.orange))
                    .frame(width: 4).position(x: x, y: geo.size.height / 2)
            }
        }
        .accessibilityLabel(Text(String(format: "%+.0f cents", cents)))
    }
}

/// Recorded takes of the loaded song.
struct TakesView: View {
    @Environment(AppModel.self) private var model
    let song: Song
    private let renamingState = State<Take?>(initialValue: nil)
    private let newNameState = State<String>(initialValue: "")
    private let deletingState = State<Take?>(initialValue: nil)

    var body: some View {
        let studio = model.studio
        VStack(alignment: .leading, spacing: 12) {
            HStack {
                Label(String(localized: "Takes", bundle: .module), systemImage: "record.circle")
                    .font(.title2.weight(.semibold))
                Spacer()
                if studio.isProcessingTake { ProgressView().controlSize(.small) }
                RecordButton()
            }
            if song.takes.isEmpty {
                Text("Record yourself playing along. Takes are aligned to the song and play back with the stems.", bundle: .module)
                    .font(.callout).foregroundStyle(.secondary)
            }
            ForEach(song.takes) { take in
                HStack(spacing: 12) {
                    Button {
                        model.updateTake(take, in: song) { $0.isMuted.toggle() }
                    } label: {
                        Image(systemName: take.isMuted ? "speaker.slash.fill" : "speaker.wave.2.fill")
                            .frame(width: 20)
                    }
                    .buttonStyle(.borderless)
                    .foregroundStyle(take.isMuted ? .secondary : Theme.accent)
                    .accessibilityLabel(Text(take.isMuted ? "Unmute" : "Mute", bundle: .module))
                    VStack(alignment: .leading, spacing: 2) {
                        Text(take.name).font(.body.weight(.medium))
                        Text("\(TimeFormatting.clock(take.start))–\(TimeFormatting.clock(take.end)) · \(Int((take.rate * 100).rounded()))% · \(take.date.formatted(date: .abbreviated, time: .shortened))")
                            .font(.caption).foregroundStyle(.secondary)
                    }
                    Spacer()
                    Slider(value: Binding(get: { Double(take.volume) },
                                          set: { v in model.updateTake(take, in: song) { $0.volume = Float(v) } }),
                           in: 0...1.5)
                        .frame(width: 140)
                        .accessibilityLabel(Text("Take volume", bundle: .module))
                    Menu {
                        Button(String(localized: "Rename…", bundle: .module)) {
                            newNameState.wrappedValue = take.name
                            renamingState.wrappedValue = take
                        }
                        Button(String(localized: "Delete…", bundle: .module), role: .destructive) {
                            deletingState.wrappedValue = take
                        }
                    } label: {
                        Image(systemName: "ellipsis.circle")
                    }
                    .menuStyle(.borderlessButton).fixedSize()
                }
                .padding(.vertical, 2)
            }
        }
        .padding(20)
        .background(Theme.panel, in: RoundedRectangle(cornerRadius: Theme.corner))
        .alert(Text("Rename Take", bundle: .module), isPresented: Binding(
            get: { renamingState.wrappedValue != nil }, set: { if !$0 { renamingState.wrappedValue = nil } })) {
            TextField(String(localized: "Name", bundle: .module), text: Binding(
                get: { newNameState.wrappedValue }, set: { newNameState.wrappedValue = $0 }))
            Button(String(localized: "Rename", bundle: .module)) {
                let name = newNameState.wrappedValue.trimmingCharacters(in: .whitespaces)
                if let take = renamingState.wrappedValue, !name.isEmpty {
                    model.updateTake(take, in: song) { $0.name = name }
                }
            }
            Button(String(localized: "Cancel", bundle: .module), role: .cancel) {}
        }
        .confirmationDialog(Text("Delete this take?", bundle: .module), isPresented: Binding(
            get: { deletingState.wrappedValue != nil }, set: { if !$0 { deletingState.wrappedValue = nil } }),
            presenting: deletingState.wrappedValue) { take in
            Button(String(localized: "Delete", bundle: .module), role: .destructive) { model.deleteTake(take, in: song) }
        } message: { _ in
            Text("The recording is removed from the library.", bundle: .module)
        }
    }
}

struct RecordButton: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        let studio = model.studio
        Button {
            Task { await studio.toggleRecording() }
        } label: {
            Label(studio.isRecording ? String(localized: "Stop Recording", bundle: .module)
                                     : String(localized: "Record", bundle: .module),
                  systemImage: studio.isRecording ? "stop.circle.fill" : "record.circle")
        }
        .tint(.red)
        .buttonStyle(.borderedProminent)
        .disabled(!studio.isRecording && studio.recordingBlockReason != nil)
        .help(studio.recordingBlockReason ?? String(localized: "Record a take (R)", bundle: .module))
    }
}

/// Practice time per day, streak and most practised songs.
struct StatisticsView: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        let stats = model.studio.stats
        ScrollView {
            VStack(alignment: .leading, spacing: 22) {
                Text("Practice Statistics", bundle: .module).font(.largeTitle.weight(.semibold))
                HStack(spacing: 16) {
                    tile(String(localized: "This week", bundle: .module), duration(stats.thisWeekSeconds))
                    tile(String(localized: "Streak", bundle: .module),
                         stats.streakDays == 1 ? String(localized: "1 day", bundle: .module)
                                               : String(localized: "\(stats.streakDays) days", bundle: .module))
                    tile(String(localized: "All time", bundle: .module), duration(stats.totalSeconds))
                }
                VStack(alignment: .leading, spacing: 10) {
                    Text("Last 7 days", bundle: .module).font(.title3.weight(.semibold))
                    Chart(stats.lastDays, id: \.date) { day in
                        BarMark(x: .value(String(localized: "Day", bundle: .module), day.date, unit: .day),
                                y: .value(String(localized: "Minutes", bundle: .module), day.seconds / 60))
                            .foregroundStyle(Theme.accent)
                            .cornerRadius(4)
                    }
                    .chartXAxis {
                        AxisMarks(values: .stride(by: .day)) { _ in
                            AxisValueLabel(format: .dateTime.weekday(.abbreviated))
                        }
                    }
                    .chartYAxisLabel(String(localized: "Minutes", bundle: .module))
                    .frame(height: 200)
                }
                .padding(20)
                .background(Theme.panel, in: RoundedRectangle(cornerRadius: Theme.corner))
                VStack(alignment: .leading, spacing: 10) {
                    Text("Most practised", bundle: .module).font(.title3.weight(.semibold))
                    if stats.topSongs.isEmpty {
                        Text("Play a song to start tracking your practice time.", bundle: .module)
                            .foregroundStyle(.secondary)
                    }
                    ForEach(stats.topSongs, id: \.songID) { total in
                        let song = model.songs.first { $0.id == total.songID }
                        HStack {
                            Text(song?.title ?? String(localized: "Deleted song", bundle: .module))
                            Spacer()
                            Text(duration(total.seconds)).monospacedDigit().foregroundStyle(.secondary)
                        }
                    }
                }
                .padding(20)
                .background(Theme.panel, in: RoundedRectangle(cornerRadius: Theme.corner))
                Text("Practice time counts only while a song is playing. It is stored on this Mac.", bundle: .module)
                    .font(.caption).foregroundStyle(.secondary)
            }
            .padding(24)
            .frame(maxWidth: 860, alignment: .leading)
            .frame(maxWidth: .infinity)
        }
        .navigationTitle(String(localized: "Practice Statistics", bundle: .module))
        .onAppear { model.studio.refreshStats() }
    }

    private func tile(_ title: String, _ value: String) -> some View {
        VStack(alignment: .leading, spacing: 4) {
            Text(title).font(.caption).foregroundStyle(.secondary)
            Text(value).font(.title.weight(.semibold)).monospacedDigit()
        }
        .padding(16)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(Theme.panel, in: RoundedRectangle(cornerRadius: Theme.corner))
    }

    private func duration(_ seconds: Double) -> String {
        let minutes = Int((seconds / 60).rounded())
        return minutes < 60 ? String(localized: "\(minutes) min", bundle: .module)
                            : String(localized: "\(minutes / 60) h \(minutes % 60) min", bundle: .module)
    }
}

/// Optional import from a web address, for media the user may download.
struct WebImportSheet: View {
    @Environment(AppModel.self) private var model
    @Environment(\.dismiss) private var dismiss
    private let addressState = State<String>(initialValue: "")
    private let confirmedState = State<Bool>(initialValue: false)

    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            Text("Import from Web Address", bundle: .module).font(.title2.weight(.semibold))
            if model.ytDlp == nil {
                Text("This optional feature uses yt-dlp, which is not installed. Install it with Homebrew (brew install yt-dlp) and open this window again.", bundle: .module)
                    .foregroundStyle(.secondary)
            }
            TextField(String(localized: "https://…", bundle: .module), text: Binding(
                get: { addressState.wrappedValue }, set: { addressState.wrappedValue = $0 }))
                .textFieldStyle(.roundedBorder)
                .disabled(model.ytDlp == nil || model.urlImportInProgress)
            Toggle(isOn: Binding(get: { confirmedState.wrappedValue }, set: { confirmedState.wrappedValue = $0 })) {
                Text("I own this recording or have the rights holder's permission to download it.", bundle: .module)
            }
            .disabled(model.ytDlp == nil)
            Text("Only freely accessible media can be downloaded: no logins, paywalls or copy protection are bypassed. The audio is imported into your library and the download is deleted.", bundle: .module)
                .font(.caption).foregroundStyle(.secondary)
            HStack {
                if model.urlImportInProgress {
                    ProgressView().controlSize(.small)
                    Text("Downloading…", bundle: .module).foregroundStyle(.secondary)
                }
                Spacer()
                Button(String(localized: "Cancel", bundle: .module), role: .cancel) {
                    model.cancelWebImport()
                    dismiss()
                }
                Button(String(localized: "Import", bundle: .module)) {
                    model.importFromWeb(addressState.wrappedValue)
                }
                .keyboardShortcut(.defaultAction)
                .disabled(model.ytDlp == nil || !confirmedState.wrappedValue || model.urlImportInProgress
                          || (try? URLDownloader.validate(addressState.wrappedValue)) == nil)
            }
        }
        .padding(22)
        .frame(width: 480)
        .onChange(of: model.urlImportInProgress) { was, now in
            if was && !now && model.alert == nil { dismiss() }
        }
    }
}
