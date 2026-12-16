import GuitarCompanionCore
import SwiftUI

/// The chord diagrams stay in fixed positions while the timing marker moves.
struct ChordGuideView: View {
    @Environment(AppModel.self) private var model
    @Environment(\.locale) private var locale
    @Environment(\.accessibilityReduceMotion) private var reduceMotion

    var body: some View {
        if let analysis = model.analysis {
            // Seeks can also happen while the transport is paused.
            TimelineView(.periodic(from: .now, by: model.isPlaying ? 1.0 / 60 : 0.1)) { _ in
                let cue = model.player.chordGuide(for: analysis, transpose: model.transposition)
                ViewThatFits(in: .horizontal) {
                    guide(cue, large: model.focusMode, stacked: false)
                    guide(cue, large: false, stacked: true)
                }
            }
        } else {
            Label(String(localized: "Practice", bundle: .appStrings), systemImage: "metronome")
                .font(.title2.weight(.semibold))
                .frame(maxWidth: .infinity, alignment: .leading)
        }
    }

    private func guide(_ cue: ChordGuide, large: Bool, stacked: Bool) -> some View {
        let hit = cue.isOnset && model.isPlaying
        return HStack(spacing: large ? 24 : 12) {
            chordPanel(cue.current, current: true, countIn: cue.isCountingIn, hit: hit, large: large, stacked: stacked)
            Group {
                if let seconds = cue.secondsRemaining {
                    ChangeTarget(seconds: seconds, progress: cue.progress, hit: hit && !reduceMotion,
                                 large: large, reduceMotion: reduceMotion)
                } else {
                    Spacer(minLength: 0)
                }
            }
            .frame(minWidth: large ? 140 : 96)
            chordPanel(cue.next, current: false, countIn: false, hit: false, large: large, stacked: stacked)
                .opacity(cue.next == nil ? 0 : 1)
                .accessibilityHidden(cue.next == nil)
        }
    }

    private func chordPanel(_ entry: ChordGuide.Entry?, current: Bool, countIn: Bool, hit: Bool,
                            large: Bool, stacked: Bool) -> some View {
        let title = countIn ? String(localized: "Count-in", bundle: .appStrings)
            : current ? String(localized: "Now", bundle: .appStrings) : String(localized: "Next", bundle: .appStrings)
        let name = entry.map { ($0.isUncertain ? "≈" : "") + $0.chord.name } ?? "–"
        let label = VStack(spacing: 0) {
            Text(title)
                .font(large ? .headline : .subheadline.weight(.semibold))
                .foregroundStyle(current ? Theme.ink : Color.secondary)
            Text(name)
                .font(.system(size: large ? 56 : 36, weight: .bold, design: .rounded))
                .foregroundStyle(current ? Theme.ink : Color.primary)
                .lineLimit(1).minimumScaleFactor(0.42)
                .frame(height: large ? 68 : 46)
            if let reading = entry?.chord.secondaryName(in: locale) {
                Text(verbatim: reading)
                    .font(large ? .body : .callout)
                    .foregroundStyle(.secondary)
                    .lineLimit(1).minimumScaleFactor(0.75)
            }
        }
        .frame(width: large ? 158 : 102)

        let layout = stacked ? AnyLayout(VStackLayout(spacing: 4)) : AnyLayout(HStackLayout(spacing: large ? 16 : 6))
        return layout {
            if current || stacked { label }
            if let entry {
                FretDiagram(shape: entry.chord.guitarShape)
                    .equatable()
                    .frame(width: large ? 152 : 106, height: large ? 142 : 98)
                    .help(String(localized: "Low E to high E. × = mute, ○ = open. Fingers 1–4 run from index to little finger. A bar means one finger covers several strings.", bundle: .appStrings))
            } else {
                Image(systemName: countIn ? "metronome" : "music.quarternote.3")
                    .font(.title).foregroundStyle(.secondary)
                    .frame(width: large ? 152 : 106, height: large ? 142 : 98)
            }
            if !current && !stacked { label }
        }
        .padding(.horizontal, large ? 16 : 8)
        .padding(.vertical, 8)
        .background(current ? Theme.accent.opacity(hit && !reduceMotion ? 0.24 : 0.09) : Color.secondary.opacity(0.06),
                    in: RoundedRectangle(cornerRadius: Theme.corner))
        .overlay {
            if hit {
                RoundedRectangle(cornerRadius: Theme.corner).strokeBorder(Theme.ink, lineWidth: 2)
            }
        }
        .accessibilityElement(children: .combine)
    }
}

private struct ChangeTarget: View {
    let seconds: Double
    let progress: Double
    let hit: Bool
    let large: Bool
    let reduceMotion: Bool

    var body: some View {
        let remaining = String(format: String(localized: "In %.1f s", bundle: .appStrings), locale: .current,
                               (seconds * 10).rounded(.up) / 10)
        VStack(spacing: 5) {
            Text(remaining)
                .font(large ? .title2.weight(.semibold) : .headline)
                .monospacedDigit().foregroundStyle(Theme.ink)
                .lineLimit(1).minimumScaleFactor(0.7)
            Canvas { context, size in
                let y = size.height / 2
                let radius: CGFloat = large ? 12 : 9
                let left = radius + 1, right = size.width - left
                let width = max(0, right - left)
                let fraction = reduceMotion ? floor(progress * 4) / 4 : progress
                let x = left + fraction * width
                func disk(_ center: CGFloat, _ r: CGFloat) -> Path {
                    Path(ellipseIn: CGRect(x: center - r, y: y - r, width: r * 2, height: r * 2))
                }
                let line = CGRect(x: left, y: y - 2, width: width, height: 4)
                context.fill(Path(line), with: .color(.secondary.opacity(0.22)))
                context.fill(Path(CGRect(x: left, y: y - 2, width: x - left, height: 4)), with: .color(Theme.accent))
                for i in 0..<4 {
                    let tick = left + width * CGFloat(i) / 4
                    context.fill(disk(tick, 3.5), with: .color(tick <= x ? Theme.ink : .secondary.opacity(0.55)))
                }
                context.fill(disk(right, radius), with: .color(hit ? Theme.accent : Theme.panel))
                context.stroke(disk(right, radius), with: .color(Theme.ink), lineWidth: 2)
                context.fill(disk(right, 3), with: .color(Theme.ink))
                if progress > 0 && !reduceMotion {
                    context.fill(disk(x, radius * 0.85), with: .color(Theme.ink))
                    context.stroke(disk(x, radius * 0.85), with: .color(Theme.panel), lineWidth: 1.5)
                }
            }
            .frame(height: large ? 30 : 24)
            .accessibilityHidden(true)
        }
        .frame(maxWidth: .infinity)
        .help(String(localized: "The dot travels over the last four beats. Play the next chord when it reaches the ring.", bundle: .appStrings))
    }
}

/// Four frets, with a nut or a starting fret number. Dots use both color
/// and finger numbers so the fingering also works in monochrome.
private struct FretDiagram: View, Equatable {
    let shape: GuitarShape

    var body: some View {
        Canvas { context, size in
            let dx = size.width / 6.6, dy = size.height / 5.3
            let left = dx * 1.05, top = dy * 0.95
            let r = dx * 0.47
            let grid = CGRect(x: left, y: top, width: dx * 5, height: dy * 4)
            let colors: [Color] = [
                Color(red: 0, green: 0.47, blue: 0.33), Color(red: 0.77, green: 0.22, blue: 0.18),
                Color(red: 0.17, green: 0.34, blue: 0.77), Color(red: 0.54, green: 0.24, blue: 0.70)
            ]
            func text(_ string: String, x: CGFloat, y: CGFloat, color: Color, size: CGFloat) {
                let t = Text(string).font(.system(size: size, weight: .bold, design: .rounded)).foregroundColor(color)
                context.draw(t, at: CGPoint(x: x, y: y))
            }
            var lines = Path()
            for string in 0..<6 {
                let x = left + dx * CGFloat(string)
                lines.move(to: CGPoint(x: x, y: top))
                lines.addLine(to: CGPoint(x: x, y: grid.maxY))
                if shape.frets[string] == nil {
                    text("×", x: x, y: top * 0.38, color: .primary, size: dx * 0.88)
                } else if shape.frets[string] == 0 {
                    let open = CGRect(x: x - r * 0.42, y: top * 0.38 - r * 0.42, width: r * 0.84, height: r * 0.84)
                    context.stroke(Path(ellipseIn: open), with: .color(.primary), lineWidth: 1.3)
                }
            }
            for fret in 0...4 {
                let y = top + CGFloat(fret) * dy
                lines.move(to: CGPoint(x: left, y: y))
                lines.addLine(to: CGPoint(x: grid.maxX, y: y))
            }
            context.stroke(lines, with: .color(.primary.opacity(0.55)), lineWidth: 1)
            if shape.firstFret == 1 {
                context.fill(Path(CGRect(x: left - 0.5, y: top - 1.5, width: grid.width + 1, height: 3)), with: .color(.primary))
            } else {
                text(String(shape.firstFret), x: dx * 0.3, y: top + dy / 2, color: .primary, size: dx * 0.68)
            }
            if let barre = shape.barre {
                let rect = CGRect(x: left + CGFloat(barre.lowerBound) * dx - r, y: top + dy / 2 - r,
                                  width: CGFloat(barre.upperBound - barre.lowerBound) * dx + r * 2, height: r * 2)
                context.fill(Path(roundedRect: rect, cornerRadius: r), with: .color(colors[0]))
                text("1", x: rect.midX, y: rect.midY, color: .white, size: dx * 0.67)
            }
            for string in 0..<6 {
                guard let fret = shape.frets[string], let finger = shape.fingers[string],
                      finger != 1 || shape.barre == nil else { continue }
                let x = left + CGFloat(string) * dx, y = top + (CGFloat(fret - shape.firstFret) + 0.5) * dy
                let dot = CGRect(x: x - r, y: y - r, width: 2 * r, height: 2 * r)
                context.fill(Path(ellipseIn: dot), with: .color(colors[finger - 1]))
                text(String(finger), x: x, y: y, color: .white, size: dx * 0.67)
            }
        }
        .accessibilityElement()
        .accessibilityLabel(Text("Frets from low E to high E", bundle: .appStrings))
        .accessibilityValue(shape.frets.map { $0.map(String.init) ?? String(localized: "muted", bundle: .appStrings) }
            .joined(separator: ", "))
    }
}
