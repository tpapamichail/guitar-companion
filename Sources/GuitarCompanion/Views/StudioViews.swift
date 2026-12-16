import Charts
import GuitarCompanionCore
import SwiftUI

/// Window with the guitar input, tuner and effects.
struct GuitarPanel: View {
    static let windowID = "guitar"
    @Environment(AppModel.self) private var model

    var body: some View {
        let studio = model.studio
        ScrollView {
            VStack(spacing: 14) {
                VStack(spacing: 12) {
                    HStack {
                        Image(systemName: "guitars").font(.title2).foregroundStyle(Theme.ink)
                        Toggle(String(localized: "Guitar Input", bundle: .appStrings), isOn: Binding(
                            get: { studio.isInputOn }, set: { on in Task { await studio.setInput(on) } }))
                            .toggleStyle(.switch).font(.headline)
                        Spacer()
                        if studio.isInputOn {
                            Text(String(format: "%.1f ms", studio.latency * 1000)).monospacedDigit()
                                .help(String(localized: "Monitoring latency", bundle: .appStrings))
                        }
                    }
                    if studio.isInputOn { LevelMeter(peak: studio.inputPeak, clipping: studio.isClipping) }
                    TunerView()
                    DisclosureGroup(String(localized: "Device and buffer", bundle: .appStrings)) {
                        hardware(studio)
                    }
                }
                .padding(16)
                .background(Theme.accent.opacity(0.08), in: RoundedRectangle(cornerRadius: Theme.corner))

                VStack(spacing: 12) {
                    HStack {
                        Label(String(localized: "Amp & Effects", bundle: .appStrings), systemImage: "hifispeaker")
                            .font(.headline)
                        Spacer()
                        Toggle(String(localized: "Monitor Guitar", bundle: .appStrings), isOn: Binding(
                            get: { studio.settings.monitoring }, set: { studio.settings.monitoring = $0 }))
                            .toggleStyle(.switch).controlSize(.small)
                    }
                    tones(studio)
                    effects(studio)
                }
                .padding(16)
                .background(Theme.panel, in: RoundedRectangle(cornerRadius: Theme.corner))

                DisclosureGroup(String(localized: "Audio Unit", bundle: .appStrings)) {
                    plugin(studio)
                }
                DisclosureGroup(String(localized: "Recording", bundle: .appStrings)) {
                    recordingSettings(studio)
                }
            }.padding(16)
        }
        .onAppear { studio.refreshDevices() }
    }

    private func tones(_ studio: StudioModel) -> some View {
        HStack(spacing: 6) {
            ForEach(RigSettings.Preset.allCases, id: \.self) { tone in
                let selected = studio.settings.activeTone == tone
                Button { studio.settings = studio.settings.applyingTone(tone) } label: {
                    HStack(spacing: 4) {
                        if selected { Image(systemName: "checkmark") }
                        Text(tone.rawValue.capitalized)
                    }
                    .font(.system(.body, design: .rounded, weight: .semibold))
                    .frame(maxWidth: .infinity, minHeight: 34)
                    .foregroundStyle(selected ? Theme.ink : Color.primary)
                    .background(selected ? Theme.accent.opacity(0.18) : Color.secondary.opacity(0.1),
                                in: RoundedRectangle(cornerRadius: 8))
                }
                .buttonStyle(.plain)
                .accessibilityAddTraits(selected ? .isSelected : [])
            }
        }
    }

    private func hardware(_ studio: StudioModel) -> some View {
        VStack {
            Picker(String(localized: "Device", bundle: .appStrings), selection: Binding(
                get: { studio.settings.inputDeviceUID ?? "" },
                set: { studio.settings.inputDeviceUID = $0.isEmpty ? nil : $0; studio.restartInput() })) {
                Text("System Default", bundle: .appStrings).tag("")
                ForEach(studio.inputDevices) { Text($0.name).tag($0.uid) }
            }
            Picker(String(localized: "Channel", bundle: .appStrings), selection: Binding(
                get: { studio.settings.inputChannel },
                set: { studio.settings.inputChannel = $0; studio.restartInput() })) {
                ForEach(Array(channelCount(studio).enumerated()), id: \.offset) { index, _ in
                    Text("Input \(index + 1)", bundle: .appStrings).tag(index)
                }
            }
            Picker(String(localized: "Buffer", bundle: .appStrings), selection: Binding(
                get: { studio.settings.bufferFrames },
                set: { studio.settings.bufferFrames = $0; studio.restartInput() })) {
                ForEach([64, 128, 256, 512, 1024], id: \.self) { Text("\($0)").tag($0) }
            }
        }.padding(.top, 8)
    }

    private func effects(_ studio: StudioModel) -> some View {
        VStack(spacing: 9) {
            knob(String(localized: "Gain", bundle: .appStrings), \.inputGainDB, RigSettings.gainRange, unit: "dB")
            knob(String(localized: "Bass", bundle: .appStrings), \.bass, RigSettings.toneRange, unit: "dB")
            knob(String(localized: "Mid", bundle: .appStrings), \.mid, RigSettings.toneRange, unit: "dB")
            knob(String(localized: "Treble", bundle: .appStrings), \.treble, RigSettings.toneRange, unit: "dB")
            knob(String(localized: "Drive", bundle: .appStrings), \.drive, 0...1, unit: "%")
            knob(String(localized: "Delay", bundle: .appStrings), \.delayMix, 0...1, unit: "%")
            if studio.settings.delayMix > 0 {
                HStack(spacing: 10) {
                    Text("Delay time", bundle: .appStrings).frame(width: 92, alignment: .leading)
                    Slider(value: Binding(get: { studio.settings.delayTime }, set: { studio.settings.delayTime = $0 }),
                           in: RigSettings.delayTimeRange)
                    Text(String(format: "%.0f ms", studio.settings.delayTime * 1000)).monospacedDigit()
                        .foregroundStyle(.secondary).frame(width: 52, alignment: .trailing)
                }
                knob(String(localized: "Feedback", bundle: .appStrings), \.delayFeedback, 0...0.9, unit: "%")
            }
            knob(String(localized: "Reverb", bundle: .appStrings), \.reverbMix, 0...1, unit: "%")
            knob(String(localized: "Volume", bundle: .appStrings), \.outputVolume, 0...1, unit: "%")
        }
    }

    private func plugin(_ studio: StudioModel) -> some View {
        VStack {
            Picker(String(localized: "Effect", bundle: .appStrings), selection: Binding(
                get: { studio.settings.plugin }, set: { studio.loadPlugin($0) })) {
                Text("None", bundle: .appStrings).tag(PluginReference?.none)
                ForEach(studio.plugins) { info in
                    Text("\(info.manufacturer) – \(info.name)").tag(PluginReference?.some(info.reference))
                }
            }
            Button(String(localized: "Show Effect Interface", bundle: .appStrings)) { studio.showPluginInterface() }
                .disabled(studio.rig?.plugin == nil)
        }
    }

    private func recordingSettings(_ studio: StudioModel) -> some View {
        VStack {
            LabeledContent(String(localized: "Latency correction", bundle: .appStrings)) {
                Stepper(value: Binding(get: { studio.settings.latencyNudgeMS }, set: { studio.settings.latencyNudgeMS = $0 }),
                        in: -200...200, step: 1) {
                    Text(String(format: "%+.0f ms", studio.settings.latencyNudgeMS)).monospacedDigit()
                }
            }
            Text("Measured input and output latency is compensated automatically. Increase the correction if takes sound late, decrease it if they sound early.", bundle: .appStrings)
                .font(.caption).foregroundStyle(.secondary)
        }
    }

    private func channelCount(_ studio: StudioModel) -> [Int] {
        let device = studio.inputDevices.first { $0.uid == (studio.settings.inputDeviceUID ?? AudioDevices.defaultInputUID) }
        return Array(0..<max(1, device?.inputChannels ?? 1))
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
            Text(clipping ? String(localized: "Clipping", bundle: .appStrings) : String(localized: "Level", bundle: .appStrings))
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
                    Text(reading.noteName).font(.system(size: 60, weight: .semibold, design: .rounded))
                    Text("\(reading.octave)").font(.title3).foregroundStyle(.secondary)
                }
                .foregroundStyle(inTune ? Theme.ink : .primary)
                CentsGauge(cents: reading.cents)
                    .frame(height: 22)
                HStack {
                    Text(String(format: "%+.0f ¢", reading.cents)).monospacedDigit()
                    Spacer()
                    Text(String(format: "%.1f Hz", reading.frequency)).monospacedDigit()
                    Spacer()
                    Text("String \(reading.nearestStandardString)", bundle: .appStrings)
                }
                .font(.caption).foregroundStyle(.secondary)
            } else {
                VStack(spacing: 10) {
                    Image(systemName: "tuningfork").font(.largeTitle).foregroundStyle(Theme.ink)
                    Text(studio.isInputOn ? String(localized: "Play a single string", bundle: .appStrings)
                                          : String(localized: "Turn on the guitar input to tune", bundle: .appStrings))
                        .multilineTextAlignment(.center)
                }
                .frame(maxWidth: .infinity, minHeight: 84)
            }
            Stepper(value: Binding(get: { model.studio.reference }, set: { model.studio.reference = $0 }),
                    in: 430...450, step: 1) {
                Text("A4 = \(Int(studio.reference)) Hz", bundle: .appStrings).font(.caption)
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
                HStack(spacing: 0) {
                    ForEach(0..<21, id: \.self) { tick in
                        Rectangle().fill(tick == 10 ? Theme.ink : Color.secondary.opacity(0.5))
                            .frame(width: 1, height: tick.isMultiple(of: 5) ? 18 : 8)
                        if tick != 20 { Spacer(minLength: 0) }
                    }
                }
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
    private let expandedState = State(initialValue: false)
    let song: Song
    private let renamingState = State<Take?>(initialValue: nil)
    private let newNameState = State<String>(initialValue: "")
    private let deletingState = State<Take?>(initialValue: nil)

    var body: some View {
        let studio = model.studio
        VStack(alignment: .leading, spacing: 12) {
            HStack {
                Button { expandedState.wrappedValue.toggle() } label: {
                    HStack(spacing: 8) {
                        Image(systemName: expandedState.wrappedValue ? "chevron.down" : "chevron.right")
                            .font(.caption.weight(.bold)).frame(width: 12)
                        Label(String(localized: "Takes", bundle: .appStrings), systemImage: "record.circle")
                        Text(String(song.takes.count)).foregroundStyle(.secondary)
                    }
                    .font(.title3.weight(.semibold))
                }
                .buttonStyle(.plain)
                Spacer()
                if studio.isProcessingTake { ProgressView().controlSize(.small) }
                RecordButton()
            }
            if expandedState.wrappedValue {
                if song.takes.isEmpty {
                    Text("Record yourself playing along. Takes are aligned to the song and play back with the stems.", bundle: .appStrings)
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
                        .accessibilityLabel(Text(take.isMuted ? "Unmute" : "Mute", bundle: .appStrings))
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
                            .accessibilityLabel(Text("Take volume", bundle: .appStrings))
                        Menu {
                            Button(String(localized: "Rename…", bundle: .appStrings)) {
                                newNameState.wrappedValue = take.name
                                renamingState.wrappedValue = take
                            }
                            Button(String(localized: "Delete…", bundle: .appStrings), role: .destructive) {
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
        }
        .padding(16)
        .background(Theme.panel, in: RoundedRectangle(cornerRadius: Theme.corner))
        .onChange(of: song.takes.count) { old, new in
            if new > old { expandedState.wrappedValue = true }
        }
        .alert(Text("Rename Take", bundle: .appStrings), isPresented: Binding(
            get: { renamingState.wrappedValue != nil }, set: { if !$0 { renamingState.wrappedValue = nil } })) {
            TextField(String(localized: "Name", bundle: .appStrings), text: Binding(
                get: { newNameState.wrappedValue }, set: { newNameState.wrappedValue = $0 }))
            Button(String(localized: "Rename", bundle: .appStrings)) {
                let name = newNameState.wrappedValue.trimmingCharacters(in: .whitespaces)
                if let take = renamingState.wrappedValue, !name.isEmpty {
                    model.updateTake(take, in: song) { $0.name = name }
                }
            }
            Button(String(localized: "Cancel", bundle: .appStrings), role: .cancel) {}
        }
        .confirmationDialog(Text("Delete this take?", bundle: .appStrings), isPresented: Binding(
            get: { deletingState.wrappedValue != nil }, set: { if !$0 { deletingState.wrappedValue = nil } }),
            presenting: deletingState.wrappedValue) { take in
            Button(String(localized: "Delete", bundle: .appStrings), role: .destructive) { model.deleteTake(take, in: song) }
        } message: { _ in
            Text("The recording is removed from the library.", bundle: .appStrings)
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
            Label(studio.isRecording ? String(localized: "Stop Recording", bundle: .appStrings)
                                     : String(localized: "Record", bundle: .appStrings),
                  systemImage: studio.isRecording ? "stop.circle.fill" : "record.circle")
        }
        .tint(.red)
        .buttonStyle(.borderedProminent)
        .disabled(!studio.isRecording && studio.recordingBlockReason != nil)
        .help(studio.recordingBlockReason ?? String(localized: "Record a take (R)", bundle: .appStrings))
    }
}

/// Practice time per day, streak and most practised songs.
struct StatisticsView: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        let stats = model.studio.stats
        let useSeconds = stats.lastDays.allSatisfy { $0.seconds < 60 }
        let unit = useSeconds ? String(localized: "Seconds", bundle: .appStrings) : String(localized: "Minutes", bundle: .appStrings)
        ScrollView {
            VStack(alignment: .leading, spacing: 22) {
                Text("Practice Statistics", bundle: .appStrings).font(.largeTitle.weight(.semibold))
                HStack(spacing: 16) {
                    tile(String(localized: "This week", bundle: .appStrings), duration(stats.thisWeekSeconds))
                    tile(String(localized: "Streak", bundle: .appStrings),
                         stats.streakDays == 1 ? String(localized: "1 day", bundle: .appStrings)
                                               : String(localized: "\(stats.streakDays) days", bundle: .appStrings))
                    tile(String(localized: "All time", bundle: .appStrings), duration(stats.totalSeconds))
                }
                VStack(alignment: .leading, spacing: 10) {
                    Text("Last 7 days", bundle: .appStrings).font(.title3.weight(.semibold))
                    Chart(stats.lastDays, id: \.date) { day in
                        BarMark(x: .value(String(localized: "Day", bundle: .appStrings), day.date, unit: .day),
                                y: .value(unit, useSeconds ? day.seconds : day.seconds / 60))
                            .foregroundStyle(Theme.accent)
                            .cornerRadius(4)
                    }
                    .chartXAxis {
                        AxisMarks(values: .stride(by: .day)) { _ in
                            AxisValueLabel(format: .dateTime.weekday(.abbreviated))
                        }
                    }
                    .chartYAxisLabel(unit)
                    .frame(height: 200)
                }
                .padding(20)
                .background(Theme.panel, in: RoundedRectangle(cornerRadius: Theme.corner))
                VStack(alignment: .leading, spacing: 10) {
                    Text("Most practised", bundle: .appStrings).font(.title3.weight(.semibold))
                    if stats.topSongs.isEmpty {
                        Text("Play a song to start tracking your practice time.", bundle: .appStrings)
                            .foregroundStyle(.secondary)
                    }
                    ForEach(stats.topSongs, id: \.songID) { total in
                        let song = model.songs.first { $0.id == total.songID }
                        HStack {
                            Text(song?.title ?? String(localized: "Deleted song", bundle: .appStrings))
                            Spacer()
                            Text(duration(total.seconds)).monospacedDigit().foregroundStyle(.secondary)
                        }
                    }
                }
                .padding(20)
                .background(Theme.panel, in: RoundedRectangle(cornerRadius: Theme.corner))
                Text("Practice time counts only while a song is playing. It is stored on this Mac.", bundle: .appStrings)
                    .font(.caption).foregroundStyle(.secondary)
            }
            .padding(24)
            .frame(maxWidth: 860, alignment: .leading)
            .frame(maxWidth: .infinity)
        }
        .navigationTitle(String(localized: "Practice Statistics", bundle: .appStrings))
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
        switch PracticeDuration(seconds: seconds) {
        case .seconds(let seconds): String(format: String(localized: "%d sec", bundle: .appStrings), seconds)
        case .minutes(let minutes): String(localized: "\(minutes) min", bundle: .appStrings)
        case .hours(let hours, let minutes): String(localized: "\(hours) h \(minutes) min", bundle: .appStrings)
        }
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
            Text("Import from Web Address", bundle: .appStrings).font(.title2.weight(.semibold))
            if model.ytDlp == nil {
                Text("This optional feature needs yt-dlp and FFmpeg. Install them with Homebrew (brew install yt-dlp ffmpeg) and open this window again.", bundle: .appStrings)
                    .foregroundStyle(.secondary)
            }
            TextField(String(localized: "https://…", bundle: .appStrings), text: Binding(
                get: { addressState.wrappedValue }, set: { addressState.wrappedValue = $0 }))
                .textFieldStyle(.roundedBorder)
                .disabled(model.ytDlp == nil || model.urlImportInProgress)
            Toggle(isOn: Binding(get: { confirmedState.wrappedValue }, set: { confirmedState.wrappedValue = $0 })) {
                Text("I own this recording or have the rights holder's permission to download it.", bundle: .appStrings)
            }
            .disabled(model.ytDlp == nil)
            Text("Only freely accessible media can be downloaded: no logins, paywalls or copy protection are bypassed. The audio is imported into your library and the download is deleted.", bundle: .appStrings)
                .font(.caption).foregroundStyle(.secondary)
            HStack {
                if model.urlImportInProgress {
                    ProgressView().controlSize(.small)
                    Text("Downloading…", bundle: .appStrings).foregroundStyle(.secondary)
                }
                Spacer()
                Button(String(localized: "Cancel", bundle: .appStrings), role: .cancel) {
                    model.cancelWebImport()
                    dismiss()
                }
                Button(String(localized: "Import", bundle: .appStrings)) {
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
