import Foundation

/// A timed sheet uses source-audio seconds, independent of playback rate.
public struct Lyrics: Sendable {
    public struct Word: Sendable {
        public let text: String
        public fileprivate(set) var chords: [String] = []
    }

    public struct Line: Sendable {
        public let start: Double?
        public let text: String
        public fileprivate(set) var words: [Word] = []
    }

    private static let metadata: Set<String> = ["ar", "al", "ti", "au", "by", "length", "offset", "re", "tool", "ve"]
    public let lines: [Line]
    public var isSynced: Bool { lines.first?.start != nil }

    public static func read(_ url: URL) throws -> String {
        let handle = try FileHandle(forReadingFrom: url)
        defer { try? handle.close() }
        let limit = 1_048_576
        let data = try handle.read(upToCount: limit + 1) ?? Data()
        guard data.count <= limit, let text = String(data: data, encoding: .utf8),
              !Lyrics(text).lines.isEmpty else { throw CocoaError(.fileReadCorruptFile) }
        return text
    }

    public init(_ source: String) {
        var offset = 0
        var timed: [(ms: Int, text: String)] = []
        var plain: [String] = []
        var hasUntimedText = false
        for raw in source.trimmingCharacters(in: .whitespacesAndNewlines).split(
            omittingEmptySubsequences: false, whereSeparator: \.isNewline
        ) {
            var line = raw.trimmingCharacters(in: .whitespaces.union(CharacterSet(charactersIn: "\u{feff}")))[...]
            if let tag = line.wholeMatch(of: /\[([a-zA-Z]+):([^\]]*)\]/),
               Self.metadata.contains(tag.1.lowercased()) {
                if tag.1.lowercased() == "offset" {
                    offset = Int(tag.2.trimmingCharacters(in: .whitespaces)) ?? 0
                }
                continue
            }
            var starts: [Int] = []
            while let tag = line.prefixMatch(of: /\[([0-9]{1,5}):([0-5][0-9])(?:\.([0-9]{1,3}))?\]\s*/) {
                let fraction = (String(tag.3 ?? "") + "000").prefix(3)
                starts.append(Int(tag.1)! * 60_000 + Int(tag.2)! * 1000 + Int(fraction)!)
                line = line[tag.range.upperBound...]
            }
            if starts.isEmpty {
                if !line.isEmpty { hasUntimedText = true }
                plain.append(String(line))
            } else {
                let text = String(line).replacing(/<[0-9]+:[0-5][0-9](?:\.[0-9]{1,3})?>/, with: "")
                plain.append(text)
                for start in starts { timed.append((start, text)) }
            }
        }
        guard !timed.isEmpty, !hasUntimedText else {
            lines = hasUntimedText ? plain.map { Line(start: nil, text: $0) } : []
            return
        }
        // Positive LRC offsets advance the display. Coalesce simultaneous translations.
        var result: [Line] = []
        for entry in timed.sorted(by: { $0.ms < $1.ms }) {
            let time = max(0, Double(entry.ms) - Double(offset)) / 1000
            var text = entry.text
            if result.last?.start == time, let previous = result.popLast() {
                text = [previous.text, text].filter { !$0.isEmpty }.joined(separator: "\n")
            }
            result.append(Line(start: time, text: text))
        }
        lines = result.contains { !$0.text.isEmpty } ? result : []
    }

    public func index(at time: Double) -> Int? { Self.index(in: lines, at: time) }

    public static func index(in rows: [Line], at time: Double) -> Int? {
        var low = 0, high = rows.count
        while low < high {
            let mid = (low + high) / 2
            guard let start = rows[mid].start else { return nil }
            if start <= time { low = mid + 1 } else { high = mid }
        }
        return low == 0 ? nil : low - 1
    }

    /// Approximate word positions within each timed line. Keep every chord change,
    /// including harmony already sounding at the line boundary and instrumental gaps.
    public func songbook(chords: [ChordSegment], duration: Double, transpose: Int) -> [Line] {
        guard isSynced, !chords.isEmpty else { return lines }
        var rows = lines
        if let first = rows.first?.start, first > 0 { rows.insert(Line(start: 0, text: ""), at: 0) }
        var remaining = chords[...]
        for i in rows.indices {
            guard let start = rows[i].start else { continue }
            let end = i + 1 < rows.count ? rows[i + 1].start ?? duration : duration
            guard end > start else { continue }
            var words = rows[i].text.split(whereSeparator: \.isWhitespace).map { Word(text: String($0)) }
            if words.isEmpty { words = [Word(text: "♪")] }
            while let segment = remaining.first, segment.end <= start { remaining.removeFirst() }
            for segment in remaining.prefix(while: { $0.start < end }) {
                guard let chord = segment.chord else { continue }
                let fraction = max(0, segment.start - start) / (end - start)
                let index = min(words.count - 1, Int(fraction * Double(words.count)))
                words[index].chords.append((segment.isUncertain ? "≈" : "") + chord.transposed(by: transpose).name)
            }
            rows[i].words = words
        }
        return rows
    }
}
