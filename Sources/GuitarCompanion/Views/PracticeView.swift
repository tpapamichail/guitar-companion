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
                Spacer()
                LoopControls()
            }
            WaveformView()
                .frame(height: 92)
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
        let x = size.width * progress
        context.fill(Path(CGRect(x: x - 1, y: 0, width: 2, height: size.height)), with: .color(.primary))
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
