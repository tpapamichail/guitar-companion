import GuitarCompanionCore
import SwiftUI

/// Waveform, A–B loop, speed and pitch for the loaded song.
struct PracticeView: View {
    @Environment(AppModel.self) private var model
    let song: Song

    var body: some View {
        VStack(spacing: 12) {
            if let mixer = model.mixer { QuickMixBar(mixer: mixer) }
            HStack(spacing: 10) {
                CurrentChordView()
                Spacer(minLength: 4)
                LoopControls(song: song)
            }
            VStack(spacing: 4) {
                WaveformView().frame(height: model.focusMode ? 170 : 116)
                if model.analysis != nil || model.analysisInProgress {
                    ChordLaneView().frame(height: model.focusMode ? 36 : 28)
                }
            }
            TempoKeyBar()
            Divider()
            HStack(alignment: .top, spacing: 28) {
                SpeedControl()
                PitchControl()
                Spacer(minLength: 0)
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
    var shortTitle: String {
        switch self {
        case .originalMix: String(localized: "Full mix", bundle: .module)
        case .guitarPractice: String(localized: "No guitar", bundle: .module)
        case .guitarSolo: String(localized: "Guitar only", bundle: .module)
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
        .help(String(localized: "Drag a range to loop. Drag either handle to adjust it.", bundle: .module))
        .accessibilityElement()
        .accessibilityLabel(Text("Waveform. Click to seek, drag to set a loop.", bundle: .module))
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
                        if resolved.measure(in: rect.size).width + 4 > rect.width {
                            // Narrow segment: try a smaller size before giving up on the name.
                            resolved = context.resolve(Text(name)
                                .font(.system(size: 8, weight: .semibold)).foregroundColor(.primary))
                        }
                        if resolved.measure(in: rect.size).width + 2 <= rect.width {
                            context.draw(resolved, at: CGPoint(x: rect.midX, y: rect.midY), anchor: .center)
                        }
                    }
                }
                .contentShape(Rectangle())
                .onTapGesture { location in
                    let time = Double(location.x / max(geo.size.width, 1)) * duration
                    if let segment = analysis.chord(at: time) { model.seek(to: segment.start) }
                }
                .help(String(localized: "≈ indicates an uncertain chord. Click to jump.", bundle: .module))
            } else if model.analysisInProgress {
                HStack(spacing: 6) {
                    ProgressView().controlSize(.small)
                    Text("Analysing tempo, key and chords…", bundle: .module).font(.caption).foregroundStyle(.secondary)
                }
            }
        }
    }
}

/// The chord at the playhead, large, with the next one.
struct CurrentChordView: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        TimelineView(.periodic(from: .now, by: 1.0 / 15)) { _ in
            if let analysis = model.analysis {
                let now = model.player.currentTime
                let current = analysis.chord(at: now)
                let next = analysis.nextChord(after: now, loop: model.loop)
                HStack(alignment: .firstTextBaseline, spacing: 10) {
                    Text(name(current))
                        .font(.system(size: model.focusMode ? 64 : 38, weight: .bold, design: .rounded))
                        .foregroundStyle(Theme.ink)
                    if let next {
                        Text("→ \(name(next))")
                            .font(.system(size: model.focusMode ? 40 : 25, weight: .medium, design: .rounded))
                    }
                }
                .lineLimit(1).minimumScaleFactor(0.6)
                .accessibilityElement(children: .combine)
            } else {
                Label(String(localized: "Practice", bundle: .module), systemImage: "metronome")
                    .font(.title2.weight(.semibold))
            }
        }
    }

    private func name(_ segment: ChordSegment?) -> String {
        guard let segment, let chord = segment.chord else { return "–" }
        return (segment.isUncertain ? "≈" : "") + chord.transposed(by: model.transposition).name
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
                    key(analysis).fixedSize()
                    Spacer(minLength: 0)
                    metronome.fixedSize()
                }
                VStack(alignment: .leading, spacing: 8) {
                    HStack { tempo(analysis); Spacer(); key(analysis) }
                    metronome
                }.frame(maxWidth: .infinity, alignment: .leading)
            }
            .font(.callout)
        }
    }

    private func tempo(_ analysis: SongAnalysis) -> some View {
        HStack(spacing: 6) {
            Image(systemName: "metronome").foregroundStyle(.secondary)
            VStack(alignment: .leading, spacing: 1) {
                Text(String(format: "%@%.0f BPM", analysis.bpmOverride == nil && analysis.bpmConfidence < 0.5 ? "≈" : "",
                            analysis.practiceBPM(rate: model.practice.rate)))
                    .font(.headline).monospacedDigit()
                if model.practice.rate != 1 {
                    Text(String(format: String(localized: "Original %.0f", bundle: .module), analysis.bpm))
                        .font(.caption).foregroundStyle(.secondary)
                }
            }
                .help(analysis.bpmOverride != nil ? String(localized: "Set by you", bundle: .module)
                      : String(format: String(localized: "Detected, confidence %d%%. Check by ear and correct if needed.", bundle: .module),
                               Int(analysis.bpmConfidence * 100)))
            Menu {
                Button(String(localized: "Half Tempo", bundle: .module)) { model.halveTempo() }
                Button(String(localized: "Double Tempo", bundle: .module)) { model.doubleTempo() }
                Button(String(localized: "+1 BPM", bundle: .module)) { model.setTempo(analysis.bpm.rounded() + 1) }
                Button(String(localized: "−1 BPM", bundle: .module)) { model.setTempo(analysis.bpm.rounded() - 1) }
                Divider()
                Button(String(localized: "Set Beat 1 at Playhead", bundle: .module)) { model.setBeatOneAtPlayhead() }
                Divider()
                Button(String(localized: "Reset to Detected", bundle: .module)) { model.resetAnalysisCorrections() }
                    .disabled(!analysis.hasCorrections)
                Button(String(localized: "Analyse Again", bundle: .module)) { model.reanalyze() }
            } label: { Image(systemName: "slider.horizontal.3") }
                .menuStyle(.borderlessButton).fixedSize()
                .help(String(localized: "Correct tempo and beat grid", bundle: .module))
            Button(String(localized: "Tap", bundle: .module)) { model.tap() }
                .help(String(localized: "Tap along to set the tempo (T)", bundle: .module))
        }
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
                    Text("Key unknown", bundle: .module)
                }
            }
            .help(analysis.keyOverride != nil ? String(localized: "Set by you", bundle: .module)
                  : String(format: String(localized: "Detected, confidence %d%%. Relative major/minor keys are easily confused.", bundle: .module),
                           Int(analysis.keyConfidence * 100)))
        }
    }

    private var metronome: some View {
        HStack(spacing: 8) {
            Toggle(isOn: Binding(get: { model.practice.metronome }, set: { model.setMetronome($0) })) {
                Label(String(localized: "Click", bundle: .module), systemImage: model.practice.metronome ? "metronome.fill" : "metronome")
            }
            .toggleStyle(.button)
            .fixedSize()
            .help(String(localized: "Metronome on the beat grid (K)", bundle: .module))
            Slider(value: Binding(get: { Double(model.practice.clickVolume) }, set: { model.setClickVolume(Float($0)) }), in: 0...1)
                .frame(width: 70)
                .accessibilityLabel(Text("Metronome volume", bundle: .module))
            Picker(selection: Binding(get: { model.practice.countInBars }, set: { model.setCountIn(bars: $0) })) {
                Text("No count-in", bundle: .module).tag(0)
                Text("Count-in 1 bar", bundle: .module).tag(1)
                Text("Count-in 2 bars", bundle: .module).tag(2)
            } label: { EmptyView() }
            .labelsHidden().fixedSize()
        }
    }
}

struct LoopControls: View {
    @Environment(AppModel.self) private var model
    let song: Song
    private let savedState = State(initialValue: false)

    var body: some View {
        HStack(spacing: 8) {
            Button { model.markLoopStart() } label: { Text("A", bundle: .module).fontWeight(.bold) }
                .help(String(localized: "Set loop start at the playhead ( [ )", bundle: .module))
            Button { model.markLoopEnd() } label: { Text("B", bundle: .module).fontWeight(.bold) }
                .help(String(localized: "Set loop end at the playhead ( ] )", bundle: .module))
            if let loop = model.loop {
                Text("\(TimeFormatting.clock(loop.start)) – \(TimeFormatting.clock(loop.end))")
                    .monospacedDigit().font(.callout).foregroundStyle(Theme.ink)
                Button { model.saveCurrentLoop() } label: { Image(systemName: "bookmark") }
                    .help(String(localized: "Save loop", bundle: .module))
                Button { model.setLoop(nil) } label: { Image(systemName: "xmark.circle") }
                    .help(String(localized: "Clear loop", bundle: .module))
            } else {
                Text("Drag to loop", bundle: .module)
                    .font(.callout).foregroundStyle(.secondary)
            }
            if !song.loops.isEmpty {
                Button { savedState.wrappedValue.toggle() } label: {
                    Label(String(song.loops.count), systemImage: "repeat")
                }
                .accessibilityLabel(Text("Saved Loops", bundle: .module))
                .help(String(localized: "Saved Loops", bundle: .module))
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
                Text("Speed", bundle: .module).foregroundStyle(.secondary)
                Text(String(format: "%d%%", Int((model.practice.rate * 100).rounded()))).monospacedDigit()
                if model.practice.rate != 1 {
                    Button(String(localized: "Reset", bundle: .module)) { model.setRate(1) }.buttonStyle(.link)
                }
            }
            Slider(value: Binding(get: { Double(model.practice.rate) },
                                  set: { model.setRate(Float(($0 * 20).rounded() / 20)) }),
                   in: 0.5...1.5)
                .frame(width: 220)
                .accessibilityLabel(Text("Playback speed", bundle: .module))
            Text("Pitch is preserved", bundle: .module).font(.caption).foregroundStyle(.secondary)
        }
    }
}

struct PitchControl: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            HStack {
                Text("Transpose", bundle: .module).foregroundStyle(.secondary)
                Text(semitoneText).monospacedDigit()
                if model.practice.pitchSemitones != 0 {
                    Button(String(localized: "Reset", bundle: .module)) { model.setPitch(0) }.buttonStyle(.link)
                }
            }
            Stepper(value: Binding(get: { Double(model.practice.pitchSemitones) },
                                   set: { model.setPitch(Float($0)) }),
                    in: -12...12, step: 1) {
                Text("Semitones", bundle: .module).font(.caption).foregroundStyle(.secondary)
            }
            .accessibilityLabel(Text("Transpose in semitones", bundle: .module))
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
                Text("Saved Loops", bundle: .module).font(.headline)
                ForEach(song.loops) { saved in
                    HStack {
                        if editing == saved.id {
                            TextField(String(localized: "Loop name", bundle: .module), text: draftState.projectedValue)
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
                            .buttonStyle(.borderless).help(String(localized: "Rename", bundle: .module))
                        Button(role: .destructive) { model.delete(saved, in: song) } label: { Image(systemName: "trash") }
                            .buttonStyle(.borderless).help(String(localized: "Delete loop", bundle: .module))
                    }
                }
            }
        }
    }
}
