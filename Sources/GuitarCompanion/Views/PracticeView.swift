import GuitarCompanionCore
import SwiftUI

/// Waveform, A–B loop, speed and pitch for the loaded song.
struct PracticeView: View {
    @Environment(AppModel.self) private var model
    let song: Song

    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            HStack {
                Label(String(localized: "Practice", bundle: .module), systemImage: "metronome")
                    .font(.title2.weight(.semibold))
                CurrentChordView()
                Spacer()
                LoopControls()
            }
            WaveformView()
                .frame(height: 92)
            ChordLaneView()
                .frame(height: 26)
            TempoKeyBar()
            HStack(alignment: .top, spacing: 28) {
                SpeedControl()
                PitchControl()
                Spacer(minLength: 0)
            }
            SavedLoopsView(song: song)
        }
        .padding(20)
        .background(Theme.panel, in: RoundedRectangle(cornerRadius: Theme.corner))
    }
}

struct WaveformView: View {
    @Environment(AppModel.self) private var model
    private let dragState = State<(start: Double, end: Double)?>(initialValue: nil)
    private var drag: (start: Double, end: Double)? {
        get { dragState.wrappedValue }
        nonmutating set { dragState.wrappedValue = newValue }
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
                    let a = fraction(value.startLocation.x, geo.size.width)
                    let b = fraction(value.location.x, geo.size.width)
                    drag = (min(a, b), max(a, b))
                }
                .onEnded { value in
                    let duration = model.player.duration
                    defer { drag = nil }
                    if abs(value.translation.width) < 4 {
                        model.seek(to: fraction(value.location.x, geo.size.width) * duration)
                    } else if let drag, let region = LoopRegion(start: drag.start * duration, end: drag.end * duration) {
                        model.setLoop(region)
                        model.seek(to: region.start)
                    }
                })
        }
        .background(Color.black.opacity(0.18), in: RoundedRectangle(cornerRadius: 8))
        .clipShape(RoundedRectangle(cornerRadius: 8))
        .accessibilityElement()
        .accessibilityLabel(Text("Waveform. Click to seek, drag to set a loop.", bundle: .module))
    }

    private func fraction(_ x: CGFloat, _ width: CGFloat) -> Double {
        width > 0 ? Double(min(max(x / width, 0), 1)) : 0
    }

    private func draw(context: GraphicsContext, size: CGSize, duration: Double, progress: Double) {
        let peaks = model.waveform
        let mid = size.height / 2
        if let loop = model.loop {
            let rect = CGRect(x: size.width * loop.start / duration, y: 0,
                              width: size.width * loop.duration / duration, height: size.height)
            context.fill(Path(rect), with: .color(Theme.accent.opacity(0.18)))
            for x in [rect.minX, rect.maxX] {
                context.fill(Path(CGRect(x: x - 1, y: 0, width: 2, height: size.height)), with: .color(Theme.accent))
            }
        }
        if let drag {
            let rect = CGRect(x: size.width * drag.start, y: 0, width: size.width * (drag.end - drag.start), height: size.height)
            context.fill(Path(rect), with: .color(Theme.accent.opacity(0.25)))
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
        let x = size.width * progress
        context.fill(Path(CGRect(x: x - 1, y: 0, width: 2, height: size.height)), with: .color(.primary))
    }
}

/// Detected chords under the waveform; faint when uncertain. Click to jump.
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
                        let label = Text(chord.transposed(by: model.transposition).name)
                            .font(.caption2.weight(.semibold)).foregroundColor(.primary.opacity(alpha + 0.2))
                        var resolved = context.resolve(label)
                        if resolved.measure(in: rect.size).width + 4 > rect.width {
                            // Narrow segment: try a smaller size before giving up on the name.
                            resolved = context.resolve(Text(chord.transposed(by: model.transposition).name)
                                .font(.system(size: 8, weight: .semibold)).foregroundColor(.primary.opacity(alpha + 0.2)))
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
                .help(String(localized: "Detected chords (estimates; faint = less certain). Click to jump.", bundle: .module))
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
                let next = analysis.chords.first { $0.start > now && $0.chord != nil && $0.chord != current?.chord }
                HStack(alignment: .firstTextBaseline, spacing: 6) {
                    Text(current?.chord?.transposed(by: model.transposition).name ?? "–")
                        .font(.title.weight(.bold)).monospaced()
                        .foregroundStyle(Theme.accent.opacity(0.4 + 0.6 * (current?.confidence ?? 0)))
                    if let chord = next?.chord {
                        Text("→ \(chord.transposed(by: model.transposition).name)").font(.callout).foregroundStyle(.secondary)
                    }
                }
                .padding(.leading, 12)
                .accessibilityLabel(Text("Current chord", bundle: .module))
            }
        }
    }
}

/// Tempo, beat grid, key, metronome and count-in, with manual correction.
struct TempoKeyBar: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        if let analysis = model.analysis {
            HStack(spacing: 14) {
                tempo(analysis).fixedSize()
                key(analysis).fixedSize()
                Spacer(minLength: 0)
                metronome.fixedSize()
            }
            .font(.callout)
        }
    }

    private func tempo(_ analysis: SongAnalysis) -> some View {
        HStack(spacing: 6) {
            Image(systemName: "metronome").foregroundStyle(.secondary)
            Text(String(format: "%@%.0f BPM", analysis.bpmOverride == nil && analysis.bpmConfidence < 0.5 ? "≈" : "", analysis.bpm))
                .monospacedDigit().fontWeight(.semibold)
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

    var body: some View {
        HStack(spacing: 8) {
            Button { model.markLoopStart() } label: { Text("A", bundle: .module).fontWeight(.bold) }
                .help(String(localized: "Set loop start at the playhead ( [ )", bundle: .module))
            Button { model.markLoopEnd() } label: { Text("B", bundle: .module).fontWeight(.bold) }
                .help(String(localized: "Set loop end at the playhead ( ] )", bundle: .module))
            if let loop = model.loop {
                Text("\(TimeFormatting.clock(loop.start)) – \(TimeFormatting.clock(loop.end))")
                    .monospacedDigit().font(.callout).foregroundStyle(Theme.accent)
                Button { model.saveCurrentLoop() } label: { Image(systemName: "bookmark") }
                    .help(String(localized: "Save loop", bundle: .module))
                Button { model.setLoop(nil) } label: { Image(systemName: "xmark.circle") }
                    .help(String(localized: "Clear loop", bundle: .module))
            } else {
                Text("Drag on the waveform to loop a section", bundle: .module)
                    .font(.caption).foregroundStyle(.secondary)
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
            Text("Pitch is preserved", bundle: .module).font(.caption).foregroundStyle(.tertiary)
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
                Text("Semitones", bundle: .module).font(.caption).foregroundStyle(.tertiary)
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
