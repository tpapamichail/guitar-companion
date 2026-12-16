import GuitarCompanionCore
import SwiftUI

/// Waveform, A–B loop, speed and pitch for the loaded song.
struct PracticeView: View {
    @Environment(AppModel.self) private var model
    let song: Song

    var body: some View {
        VStack(spacing: 12) {
            if let mixer = model.mixer { QuickMixBar(mixer: mixer) }
            PracticeDisplayView(song: song)
            VStack(spacing: 4) {
                WaveformView().frame(height: model.focusMode ? 170 : 116)
                if model.analysis != nil || model.analysisInProgress {
                    ChordLaneView().frame(height: model.focusMode ? 36 : 28)
                }
            }
            TempoKeyBar()
            Divider()
            ViewThatFits(in: .horizontal) {
                HStack(alignment: .top, spacing: 24) {
                    SpeedControl()
                    PitchControl()
                    Spacer(minLength: 0)
                    LoopControls(song: song).fixedSize()
                }
                VStack(alignment: .leading, spacing: 10) {
                    LoopControls(song: song)
                    HStack(alignment: .top, spacing: 24) { SpeedControl(); PitchControl() }
                }
                .frame(maxWidth: .infinity, alignment: .leading)
            }
        }
        .padding(16)
        .background(Theme.panel, in: RoundedRectangle(cornerRadius: Theme.corner))
    }
}

private struct QuickMixBar: View {
    @Environment(AppModel.self) private var model
    let mixer: MixerState

    var body: some View {
        HStack(spacing: 6) {
            ForEach(PracticePreset.quickMixes(for: mixer.stems), id: \.self) { preset in
                let selected = PracticePreset.matching(mixer) == preset
                Button { model.applyPreset(preset) } label: {
                    HStack(spacing: 6) {
                        if selected { Image(systemName: "checkmark") }
                        Text(preset.shortTitle)
                    }
                    .font(.body.weight(.semibold))
                    .frame(maxWidth: .infinity, minHeight: model.focusMode ? 42 : 34)
                    .foregroundStyle(selected ? Theme.ink : Color.primary)
                    .background(selected ? Theme.accent.opacity(0.18) : Color.secondary.opacity(0.09),
                                in: RoundedRectangle(cornerRadius: 8))
                }
                .buttonStyle(.plain)
                .accessibilityAddTraits(selected ? .isSelected : [])
            }
        }
    }
}

private extension PracticePreset {
    @MainActor var shortTitle: String {
        switch self {
        case .originalMix: String(localized: "Full mix", bundle: .appStrings)
        case .guitarPractice: String(localized: "No guitar", bundle: .appStrings)
        case .guitarSolo: String(localized: "Guitar only", bundle: .appStrings)
        default: localizedName
        }
    }
}

struct WaveformView: View {
    @Environment(AppModel.self) private var model
    private let dragState = State<LoopRegion?>(initialValue: nil)

    private func region(for gesture: DragGesture.Value, width: CGFloat) -> LoopRegion? {
        let duration = model.player.duration
        guard width > 0, duration > 0 else { return nil }
        let a = fraction(gesture.startLocation.x, width) * duration
        let b = fraction(gesture.location.x, width) * duration
        if let loop = model.loop {
            let left = abs(a - loop.start), right = abs(a - loop.end)
            if min(left, right) * width / duration <= 10 {
                return loop.moving(left <= right ? .start : .end, to: b, duration: duration)
            }
        }
        return LoopRegion(start: min(a, b), end: max(a, b))
    }

    var body: some View {
        GeometryReader { geo in
            TimelineView(.periodic(from: .now, by: 1.0 / 30)) { _ in
                let duration = max(model.player.duration, 0.001)
                let progress = model.player.currentTime / duration
                Canvas { context, size in
                    draw(context: context, size: size, duration: duration, progress: progress)
                }
            }
            .contentShape(Rectangle())
            .gesture(DragGesture(minimumDistance: 0)
                .onChanged { value in
                    dragState.wrappedValue = region(for: value, width: geo.size.width)
                }
                .onEnded { value in
                    defer { dragState.wrappedValue = nil }
                    if abs(value.translation.width) < 3 {
                        model.seek(to: fraction(value.location.x, geo.size.width) * model.player.duration)
                    } else if let region = region(for: value, width: geo.size.width) {
                        model.setLoop(region)
                        model.seek(to: region.start)
                    }
                })
        }
        .background(Color.secondary.opacity(0.10), in: RoundedRectangle(cornerRadius: 8))
        .clipShape(RoundedRectangle(cornerRadius: 8))
        .help(String(localized: "Drag a range to loop. Drag either handle to adjust it.", bundle: .appStrings))
        .accessibilityElement()
        .accessibilityLabel(Text("Waveform. Click to seek, drag to set a loop.", bundle: .appStrings))
    }

    private func fraction(_ x: CGFloat, _ width: CGFloat) -> Double {
        width > 0 ? Double(min(max(x / width, 0), 1)) : 0
    }

    private func draw(context: GraphicsContext, size: CGSize, duration: Double, progress: Double) {
        let peaks = model.waveform
        let mid = size.height / 2
        let region = dragState.wrappedValue ?? model.loop
        if let loop = region {
            let rect = CGRect(x: size.width * loop.start / duration, y: 0,
                              width: size.width * loop.duration / duration, height: size.height)
            context.fill(Path(rect), with: .color(Theme.accent.opacity(0.22)))
        }
        if !peaks.isEmpty {
            let step = size.width / CGFloat(peaks.count)
            var played = Path(), unplayed = Path()
            for (i, peak) in peaks.enumerated() {
                let x = CGFloat(i) * step
                let h = max(1, CGFloat(peak) * (size.height - 8))
                let bar = CGRect(x: x, y: mid - h / 2, width: max(step - 0.5, 0.5), height: h)
                if Double(i) / Double(peaks.count) < progress { played.addRect(bar) } else { unplayed.addRect(bar) }
            }
            context.fill(unplayed, with: .color(.secondary.opacity(0.55)))
            context.fill(played, with: .color(Theme.accent))
        } else {
            context.fill(Path(CGRect(x: 0, y: mid - 0.5, width: size.width, height: 1)), with: .color(.secondary))
        }
        if let analysis = model.analysis {
            // Beat grid ticks along the top edge; bar starts are taller.
            let beats = analysis.beatTimes(duration: duration)
            if size.width / CGFloat(max(beats.count, 1)) >= 3 {
                var ticks = Path(), bars = Path()
                for (index, time) in beats.enumerated() {
                    let bx = size.width * time / duration
                    if analysis.isDownbeat(index: index) { bars.addRect(CGRect(x: bx, y: 0, width: 1, height: 9)) }
                    else { ticks.addRect(CGRect(x: bx, y: 0, width: 1, height: 4)) }
                }
                context.fill(ticks, with: .color(.secondary.opacity(0.5)))
                context.fill(bars, with: .color(.secondary.opacity(0.9)))
            }
        }
        if let region {
            for time in [region.start, region.end] {
                let edge = size.width * time / duration
                context.fill(Path(CGRect(x: edge - 1.5, y: 0, width: 3, height: size.height)), with: .color(Theme.ink))
                let handle = CGRect(x: min(size.width - 12, max(0, edge - 6)), y: mid - 15, width: 12, height: 30)
                context.fill(Path(roundedRect: handle, cornerRadius: 5), with: .color(Theme.ink))
                context.fill(Path(CGRect(x: handle.midX - 1, y: mid - 7, width: 2, height: 14)), with: .color(Theme.panel))
            }
        }
        let x = size.width * progress
        context.fill(Path(CGRect(x: x - 1, y: 0, width: 2, height: size.height)), with: .color(.primary))
    }
}

/// Detected chords under the waveform. An approximation sign marks low confidence.
struct ChordLaneView: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        GeometryReader { geo in
            if let analysis = model.analysis {
                let duration = max(model.player.duration, 0.001)
                Canvas { context, size in
                    for segment in analysis.chords {
                        guard let chord = segment.chord else { continue }
                        let rect = CGRect(x: size.width * segment.start / duration, y: 2,
                                          width: max(1, size.width * (segment.end - segment.start) / duration - 1),
                                          height: size.height - 4)
                        let alpha = 0.25 + 0.55 * segment.confidence
                        context.fill(Path(roundedRect: rect, cornerRadius: 3), with: .color(Theme.accent.opacity(alpha * 0.45)))
                        let name = (segment.isUncertain ? "≈" : "") + chord.transposed(by: model.transposition).name
                        let label = Text(name)
                            .font(.body.weight(.semibold)).foregroundColor(.primary)
                        var resolved = context.resolve(label)
                        if resolved.measure(in: CGSize(width: .infinity, height: rect.height)).width + 4 > rect.width {
                            // Narrow segment: try a smaller size before giving up on the name.
                            resolved = context.resolve(Text(name)
                                .font(.system(size: 8, weight: .semibold)).foregroundColor(.primary))
                        }
                        if resolved.measure(in: CGSize(width: .infinity, height: rect.height)).width + 2 <= rect.width {
                            context.draw(resolved, at: CGPoint(x: rect.midX, y: rect.midY), anchor: .center)
                        }
                    }
                }
                .contentShape(Rectangle())
                .onTapGesture { location in
                    let time = Double(location.x / max(geo.size.width, 1)) * duration
                    if let segment = analysis.chord(at: time) { model.seek(to: segment.start) }
                }
                .help(String(localized: "≈ indicates an uncertain chord. Click to jump.", bundle: .appStrings))
            } else if model.analysisInProgress {
                HStack(spacing: 6) {
                    ProgressView().controlSize(.small)
                    Text("Analysing tempo, key and chords…", bundle: .appStrings).font(.caption).foregroundStyle(.secondary)
                }
            }
        }
    }
}

/// Tempo, beat grid, key, metronome and count-in, with manual correction.
struct TempoKeyBar: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        if let analysis = model.analysis {
            ViewThatFits(in: .horizontal) {
                HStack(spacing: 12) {
                    tempo(analysis).fixedSize()
                    meter(analysis).fixedSize()
                    key(analysis).fixedSize()
                    Spacer(minLength: 0)
                    metronome(analysis).fixedSize()
                }
                VStack(alignment: .leading, spacing: 8) {
                    HStack { tempo(analysis); meter(analysis); Spacer(); key(analysis) }
                    metronome(analysis)
                }.frame(maxWidth: .infinity, alignment: .leading)
            }
            .font(.callout)
        }
    }

    private func tempo(_ analysis: SongAnalysis) -> some View {
        HStack(spacing: 6) {
            Image(systemName: "metronome").foregroundStyle(.secondary)
            TimelineView(.periodic(from: .now, by: 0.25)) { _ in
                let time = model.player.currentTime
                let uncertain = analysis.bpmOverride == nil && analysis.bpmConfidence < 0.5
                VStack(alignment: .leading, spacing: 1) {
                    Text(String(format: "%@%.0f BPM", uncertain ? "≈" : "",
                                analysis.practiceBPM(rate: model.practice.rate, at: time)))
                        .font(.headline).monospacedDigit()
                    if model.practice.rate != 1 {
                        Text(String(format: String(localized: "Original %.0f", bundle: .appStrings),
                                    analysis.practiceBPM(rate: 1, at: time)))
                            .font(.caption).foregroundStyle(.secondary)
                    }
                }
            }
            .help(analysis.bpmOverride != nil ? String(localized: "Set by you", bundle: .appStrings)
                      : String(format: String(localized: "Detected, confidence %d%%. Check by ear and correct if needed.", bundle: .appStrings),
                               Int(analysis.bpmConfidence * 100)))
            Menu {
                if analysis.detectedBeats != nil {
                    Toggle(isOn: Binding(get: { analysis.followsTempoChanges }, set: { model.followTempoChanges($0) })) {
                        Text("Follow tempo changes", bundle: .appStrings)
                    }
                    Divider()
                }
                Button(String(localized: "Half Tempo", bundle: .appStrings)) { model.adjustTempo { $0 / 2 } }
                Button(String(localized: "Double Tempo", bundle: .appStrings)) { model.adjustTempo { $0 * 2 } }
                Button(String(localized: "+1 BPM", bundle: .appStrings)) { model.adjustTempo { $0.rounded() + 1 } }
                Button(String(localized: "−1 BPM", bundle: .appStrings)) { model.adjustTempo { $0.rounded() - 1 } }
                Divider()
                Button(String(localized: "Set Beat 1 at Playhead", bundle: .appStrings)) { model.setBeatOneAtPlayhead() }
                Divider()
                Button(String(localized: "Reset to Detected", bundle: .appStrings)) { model.resetAnalysisCorrections() }
                    .disabled(!analysis.hasCorrections)
                Button(String(localized: "Analyse Again", bundle: .appStrings)) { model.reanalyze() }
            } label: { Image(systemName: "slider.horizontal.3") }
                .menuStyle(.borderlessButton).fixedSize()
                .help(String(localized: "Correct tempo and beat grid", bundle: .appStrings))
            Button(String(localized: "Tap", bundle: .appStrings)) { model.tap() }
                .help(String(localized: "Tap along to set the tempo (T)", bundle: .appStrings))
        }
    }

    private func meter(_ analysis: SongAnalysis) -> some View {
        let automatic = analysis.meterOverride == nil
        let uncertain = automatic && analysis.meterConfidence < 0.5
        let detected = analysis.detectedMeter?.meter.label ?? "≈4/4"
        let confidence = String(format: String(localized: "Detected, confidence %d%%. Check by ear and correct if needed.", bundle: .appStrings),
                                Int(analysis.meterConfidence * 100))
        return Menu {
            if analysis.clickDivision > 1 {
                Text(String(format: String(localized: "%d clicks per pulse", bundle: .appStrings), analysis.clickDivision))
            }
            Picker(selection: Binding(get: { analysis.meterOverride }, set: { choice in
                model.updateAnalysis { $0.meterOverride = choice }
            })) {
                Text(String(format: String(localized: "Automatic (%@)", bundle: .appStrings), detected))
                    .tag(Meter?.none)
                Divider()
                ForEach(Meter.allCases, id: \.self) { meter in
                    Text(verbatim: meter.label).tag(Optional(meter))
                }
            } label: { Text("Time signature", bundle: .appStrings) }
            .pickerStyle(.inline)
            Divider()
            Button(String(localized: "Set Beat 1 at Playhead", bundle: .appStrings)) { model.setBeatOneAtPlayhead() }
        } label: {
            Text(verbatim: (uncertain ? "≈" : "") + analysis.meter.label).monospacedDigit()
        }
        .menuStyle(.borderlessButton).fixedSize()
        .accessibilityLabel(Text("Time signature", bundle: .appStrings))
        .accessibilityValue(Text(verbatim: analysis.meter.label))
        .help(automatic ? confidence : String(localized: "Set by you", bundle: .appStrings))
    }

    private func key(_ analysis: SongAnalysis) -> some View {
        HStack(spacing: 6) {
            Image(systemName: "music.quarternote.3").foregroundStyle(.secondary)
            Menu {
                ForEach(MusicalKey.all, id: \.self) { key in
                    Button { model.setKey(key) } label: {
                        if key == analysis.key { Label(key.name, systemImage: "checkmark") } else { Text(key.name) }
                    }
                }
            } label: {
                if let key = analysis.key {
                    let heard = key.transposed(by: model.transposition)
                    Text(model.transposition == 0 ? key.name : "\(key.shortName) → \(heard.shortName)")
                } else {
                    Text("Key unknown", bundle: .appStrings)
                }
            }
            .help(analysis.keyOverride != nil ? String(localized: "Set by you", bundle: .appStrings)
                  : String(format: String(localized: "Detected, confidence %d%%. Relative major/minor keys are easily confused.", bundle: .appStrings),
                           Int(analysis.keyConfidence * 100)))
        }
    }

    private func metronome(_ analysis: SongAnalysis) -> some View {
        HStack(spacing: 8) {
            Toggle(isOn: Binding(get: { model.practice.metronome }, set: { model.setMetronome($0) })) {
                Label(String(localized: "Click", bundle: .appStrings), systemImage: model.practice.metronome ? "metronome.fill" : "metronome")
            }
            .toggleStyle(.button)
            .fixedSize()
            .help(String(localized: "Metronome on the beat grid (K)", bundle: .appStrings))
            MetronomeLights(analysis: analysis)
            Slider(value: Binding(get: { Double(model.practice.clickVolume) }, set: { model.setClickVolume(Float($0)) }), in: 0...1)
                .frame(width: 70)
                .accessibilityLabel(Text("Metronome volume", bundle: .appStrings))
            Picker(selection: Binding(get: { model.practice.countInBars }, set: { model.setCountIn(bars: $0) })) {
                Text("No count-in", bundle: .appStrings).tag(0)
                Text("Count-in 1 bar", bundle: .appStrings).tag(1)
                Text("Count-in 2 bars", bundle: .appStrings).tag(2)
            } label: { EmptyView() }
            .labelsHidden().fixedSize()
        }
    }
}

/// Beat numbers hold their position when the click is off or paused.
private struct MetronomeLights: View {
    @Environment(AppModel.self) private var model
    @Environment(\.accessibilityReduceMotion) private var reduceMotion
    let analysis: SongAnalysis

    var body: some View {
        TimelineView(.animation(minimumInterval: 1.0 / 30, paused: !model.isPlaying)) { _ in
            let beat = model.player.metronomeBeat(for: analysis)
            let groups = analysis.meter.groupStarts
            let compact = analysis.beatsPerBar > 7
            HStack(spacing: compact ? 2 : 4) {
                ForEach(0..<analysis.beatsPerBar, id: \.self) { index in
                    let active = beat?.number == index + 1
                    let color = index == 0 ? Color.orange : Theme.accent
                    let pulse = active && !reduceMotion ? beat?.pulse ?? 0 : 0
                    Text(String(index + 1))
                        .font(.system(size: 12, weight: .bold, design: .rounded))
                        .foregroundStyle(active ? Color.black : Color.secondary)
                        .frame(width: compact ? 19 : 21, height: compact ? 19 : 21)
                        .background(active ? color : Color.secondary.opacity(0.10), in: Circle())
                        .overlay {
                            if index == 0 || groups.contains(index) {
                                Circle().strokeBorder(color.opacity(0.75), lineWidth: 1.5)
                            }
                        }
                        .background(Circle().fill(color.opacity(pulse * 0.35)).padding(-4 * pulse))
                        .padding(.leading, groups.contains(index) ? 4 : 0)
                }
            }
            .padding(.horizontal, 3)
            .accessibilityElement(children: .ignore)
            .accessibilityLabel(Text("Visual metronome", bundle: .appStrings))
            .accessibilityValue(beat.map {
                String(format: String(localized: "Beat %d of %d", bundle: .appStrings), $0.number, analysis.beatsPerBar)
            } ?? "")
        }
        .help(String(localized: "Orange marks beat one. Teal rings mark group starts. For a silent pulse, turn the metronome volume down to zero.", bundle: .appStrings))
    }
}

struct LoopControls: View {
    @Environment(AppModel.self) private var model
    let song: Song
    private let savedState = State(initialValue: false)

    var body: some View {
        HStack(spacing: 8) {
            Button { model.markLoopStart() } label: { Text("A", bundle: .appStrings).fontWeight(.bold) }
                .help(String(localized: "Set loop start at the playhead ( [ )", bundle: .appStrings))
            Button { model.markLoopEnd() } label: { Text("B", bundle: .appStrings).fontWeight(.bold) }
                .help(String(localized: "Set loop end at the playhead ( ] )", bundle: .appStrings))
            if let loop = model.loop {
                Text("\(TimeFormatting.clock(loop.start)) – \(TimeFormatting.clock(loop.end))")
                    .monospacedDigit().font(.callout).foregroundStyle(Theme.ink)
                Button { model.saveCurrentLoop() } label: { Image(systemName: "bookmark") }
                    .help(String(localized: "Save loop", bundle: .appStrings))
                Button { model.setLoop(nil) } label: { Image(systemName: "xmark.circle") }
                    .help(String(localized: "Clear loop", bundle: .appStrings))
            } else {
                Text("Drag to loop", bundle: .appStrings)
                    .font(.callout).foregroundStyle(.secondary)
            }
            if !song.loops.isEmpty {
                Button { savedState.wrappedValue.toggle() } label: {
                    Label(String(song.loops.count), systemImage: "repeat")
                }
                .accessibilityLabel(Text("Saved Loops", bundle: .appStrings))
                .help(String(localized: "Saved Loops", bundle: .appStrings))
                .popover(isPresented: savedState.projectedValue) {
                    ScrollView { SavedLoopsView(song: song).padding() }
                        .frame(width: 380, height: min(320, 70 + CGFloat(song.loops.count) * 32))
                }
            }
        }
        .buttonStyle(.bordered)
    }
}

struct SpeedControl: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            HStack {
                Text("Speed", bundle: .appStrings).foregroundStyle(.secondary)
                Text(String(format: "%d%%", Int((model.practice.rate * 100).rounded()))).monospacedDigit()
                if model.practice.rate != 1 {
                    Button(String(localized: "Reset", bundle: .appStrings)) { model.setRate(1) }.buttonStyle(.link)
                }
            }
            Slider(value: Binding(get: { Double(model.practice.rate) },
                                  set: { model.setRate(Float(($0 * 20).rounded() / 20)) }),
                   in: 0.5...1.5)
                .frame(width: 220)
                .accessibilityLabel(Text("Playback speed", bundle: .appStrings))
            Text("Pitch is preserved", bundle: .appStrings).font(.caption).foregroundStyle(.secondary)
        }
    }
}

struct PitchControl: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            HStack {
                Text("Transpose", bundle: .appStrings).foregroundStyle(.secondary)
                Text(semitoneText).monospacedDigit()
                if model.practice.pitchSemitones != 0 {
                    Button(String(localized: "Reset", bundle: .appStrings)) { model.setPitch(0) }.buttonStyle(.link)
                }
            }
            Stepper(value: Binding(get: { Double(model.practice.pitchSemitones) },
                                   set: { model.setPitch(Float($0)) }),
                    in: -12...12, step: 1) {
                Text("Semitones", bundle: .appStrings).font(.caption).foregroundStyle(.secondary)
            }
            .accessibilityLabel(Text("Transpose in semitones", bundle: .appStrings))
        }
    }

    private var semitoneText: String {
        let st = Int(model.practice.pitchSemitones)
        return st == 0 ? "0" : String(format: "%+d", st)
    }
}

struct SavedLoopsView: View {
    @Environment(AppModel.self) private var model
    let song: Song
    private let editingState = State<UUID?>(initialValue: nil)
    private var editing: UUID? {
        get { editingState.wrappedValue }
        nonmutating set { editingState.wrappedValue = newValue }
    }
    private let draftState = State<String>(initialValue: "")

    var body: some View {
        if !song.loops.isEmpty {
            VStack(alignment: .leading, spacing: 6) {
                Text("Saved Loops", bundle: .appStrings).font(.headline)
                ForEach(song.loops) { saved in
                    HStack {
                        if editing == saved.id {
                            TextField(String(localized: "Loop name", bundle: .appStrings), text: draftState.projectedValue)
                                .textFieldStyle(.roundedBorder)
                                .frame(maxWidth: 220)
                                .onSubmit { model.rename(saved, to: draftState.wrappedValue, in: song); editing = nil }
                        } else {
                            Button { model.activate(saved) } label: {
                                Label(saved.name, systemImage: model.loop == saved.region ? "repeat.circle.fill" : "repeat")
                            }
                            .buttonStyle(.borderless)
                        }
                        Text("\(TimeFormatting.clock(saved.region.start)) – \(TimeFormatting.clock(saved.region.end))")
                            .monospacedDigit().font(.caption).foregroundStyle(.secondary)
                        Spacer()
                        Button { draftState.wrappedValue = saved.name; editing = saved.id } label: { Image(systemName: "pencil") }
                            .buttonStyle(.borderless).help(String(localized: "Rename", bundle: .appStrings))
                        Button(role: .destructive) { model.delete(saved, in: song) } label: { Image(systemName: "trash") }
                            .buttonStyle(.borderless).help(String(localized: "Delete loop", bundle: .appStrings))
                    }
                }
            }
        }
    }
}
