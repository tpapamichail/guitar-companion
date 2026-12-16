import GuitarCompanionCore
import SwiftUI

struct PracticeDisplayView: View {
    @Environment(AppModel.self) private var model
    let song: Song

    var body: some View {
        @Bindable var model = model
        HStack {
            Picker(String(localized: "Practice", bundle: .appStrings), selection: $model.practiceDisplay) {
                Text("Chord diagrams", bundle: .appStrings).tag(AppModel.PracticeDisplay.diagrams)
                Text("Lyrics", bundle: .appStrings).tag(AppModel.PracticeDisplay.lyrics)
                Text("Lyrics + Chords", bundle: .appStrings).tag(AppModel.PracticeDisplay.songbook)
            }
            .labelsHidden().pickerStyle(.segmented)
            if song.lyrics != nil && model.practiceDisplay != .diagrams {
                Button { model.editingLyrics = true } label: {
                    Image(systemName: "square.and.pencil")
                }
                .help(String(localized: "Edit Lyrics…", bundle: .appStrings))
                .accessibilityLabel(Text("Edit Lyrics…", bundle: .appStrings))
            }
        }
        .sheet(isPresented: $model.editingLyrics) { LyricsEditor(song: song) }

        if model.practiceDisplay == .diagrams {
            ChordGuideView()
        } else if let source = song.lyrics {
            let lyrics = Lyrics(source)
            let combined = model.practiceDisplay == .songbook
            let rows = combined ? lyrics.songbook(chords: model.analysis?.chords ?? [],
                                                   duration: model.player.duration, transpose: model.transposition)
                                : lyrics.lines
            LyricsReader(rows: rows, synced: lyrics.isSynced, combined: combined)
                .id(model.practiceDisplay)
        } else {
            VStack(spacing: 10) {
                Image(systemName: "text.quote").font(.largeTitle).foregroundStyle(Theme.ink)
                Text("Search LRCLIB, transcribe vocals, import a file or paste lyrics.", bundle: .appStrings)
                    .foregroundStyle(.secondary)
                Button(String(localized: "Add Lyrics…", bundle: .appStrings)) { model.editingLyrics = true }
                    .buttonStyle(.borderedProminent)
            }
            .frame(maxWidth: .infinity, minHeight: 150)
        }
    }
}

private struct LyricsReader: View {
    @Environment(\.locale) private var locale
    @Environment(AppModel.self) private var model
    @Environment(\.accessibilityReduceMotion) private var reduceMotion
    private let followState = State(initialValue: true)
    let rows: [Lyrics.Line]
    let synced: Bool
    let combined: Bool

    var body: some View {
        TimelineView(.periodic(from: .now, by: 0.1)) { _ in
            let current = model.player.lyricIndex(in: rows)
            VStack(spacing: 6) {
                HStack {
                    if combined {
                        if let analysis = model.analysis {
                            let cue = model.player.chordGuide(for: analysis, transpose: model.transposition)
                            Text(cue.current.map { ($0.isUncertain ? "≈" : "") + $0.chord.name } ?? "–")
                                .font(.title2.bold()).foregroundStyle(Theme.ink).frame(minWidth: 44)
                            if let reading = cue.current?.chord.secondaryName(in: locale) {
                                Text(verbatim: reading).font(.callout).foregroundStyle(.secondary).lineLimit(1)
                            }
                        }
                    }
                    if !synced {
                        Text("Plain text · Add LRC timestamps to sync lines.", bundle: .appStrings)
                    } else if combined {
                        Text("Approximate chord positions", bundle: .appStrings)
                    } else {
                        Text("Click a line to jump to it.", bundle: .appStrings)
                    }
                    Spacer()
                    if synced {
                        Toggle(String(localized: "Auto-scroll", bundle: .appStrings), isOn: followState.projectedValue)
                            .toggleStyle(.switch).controlSize(.small)
                    }
                }
                .foregroundStyle(.secondary).font(.callout)
                ScrollViewReader { proxy in
                    ScrollView {
                        LazyVStack(alignment: .leading, spacing: 4) {
                            ForEach(rows.indices, id: \.self) { i in
                                let line = rows[i]
                                if let start = line.start {
                                    Button {
                                        if let loop = model.loop, !loop.contains(start) { model.setLoop(nil) }
                                        model.seek(to: start)
                                    } label: {
                                        row(line, active: current == i)
                                    }
                                    .buttonStyle(.plain)
                                    .disabled(start >= model.player.duration)
                                    .accessibilityAddTraits(current == i ? .isSelected : [])
                                } else {
                                    row(line, active: false)
                                }
                            }
                        }
                        .padding(.horizontal, 8)
                    }
                    .onChange(of: current, initial: true) { previous, next in
                        guard followState.wrappedValue else { return }
                        withAnimation(reduceMotion || previous == nil ? nil : .easeInOut(duration: 0.22)) {
                            proxy.scrollTo(next ?? 0, anchor: .center)
                        }
                    }
                    .onChange(of: followState.wrappedValue) { _, follow in
                        if follow { proxy.scrollTo(current ?? 0, anchor: .center) }
                    }
                }
                .frame(height: model.focusMode ? 380 : 230)
            }
        }
    }

    private func row(_ line: Lyrics.Line, active: Bool) -> some View {
        let size: CGFloat = combined ? (model.focusMode ? 23 : 17) : (model.focusMode ? 32 : 23)
        return HStack(alignment: .center, spacing: 12) {
            if let time = line.start {
                Text(TimeFormatting.clock(time)).font(.caption.monospacedDigit())
                    .foregroundStyle(active ? Theme.ink : Color.secondary)
                    .frame(minWidth: 38, alignment: .trailing)
            }
            if line.words.isEmpty {
                Text(verbatim: line.text.isEmpty && synced ? "♪" : line.text)
                    .fixedSize(horizontal: false, vertical: true)
            } else {
                WordFlow(spacing: size * 0.30) {
                    ForEach(line.words.indices, id: \.self) { i in
                        let word = line.words[i]
                        VStack(alignment: .leading, spacing: 1) {
                            Text(verbatim: word.chords.isEmpty ? " " : word.chords.joined(separator: "  "))
                                .font(.system(size: size * 0.85, weight: .bold, design: .rounded))
                                .foregroundStyle(Theme.ink)
                            Text(verbatim: word.text)
                        }
                    }
                }
            }
        }
        .font(.system(size: size, weight: combined ? .medium : .bold, design: .rounded))
        .foregroundStyle(active || combined || !synced ? Color.primary : Color.secondary)
        .padding(.vertical, 7).padding(.horizontal, 10)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(active ? Theme.accent.opacity(0.16) : .clear, in: RoundedRectangle(cornerRadius: 8))
        .contentShape(Rectangle())
    }
}

/// Wrap a chord and its word together when the practice pane gets narrow.
private struct WordFlow: Layout {
    let spacing: CGFloat

    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        arrange(width: proposal.width ?? .infinity, subviews: subviews, origin: nil)
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        _ = arrange(width: bounds.width, subviews: subviews, origin: bounds.origin)
    }

    private func arrange(width: CGFloat, subviews: Subviews, origin: CGPoint?) -> CGSize {
        var x: CGFloat = 0, y: CGFloat = 0, height: CGFloat = 0, used: CGFloat = 0
        for view in subviews {
            let proposal = ProposedViewSize(width: width.isFinite ? width : nil, height: nil)
            let size = view.sizeThatFits(proposal)
            if x > 0 && x + size.width > width {
                x = 0
                y += height + spacing
                height = 0
            }
            if let origin {
                view.place(at: CGPoint(x: origin.x + x, y: origin.y + y), proposal: ProposedViewSize(size))
            }
            height = max(height, size.height)
            used = max(used, x + size.width)
            x += size.width + spacing
        }
        return CGSize(width: used, height: y + height)
    }
}
