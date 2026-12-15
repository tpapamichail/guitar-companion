import Foundation

public struct TranscribedWord: Decodable, Equatable, Sendable {
    let word: String
    let start: Double
    let end: Double
}

public enum TranscriptionError: Error, Equatable {
    case unavailable, noWords
}

extension Lyrics {
    public static let transcriptionLanguages = ["auto", "el", "en", "ar", "de", "es", "fr", "it",
                                                "ja", "ko", "nl", "pl", "pt", "vi", "zh"]

    /// Group aligned words into editable LRC lines and clear the highlight over long gaps.
    public static func transcribed(_ words: [TranscribedWord], duration: Double) throws -> String {
        func stamp(_ time: Double) -> String {
            let ms = Int((time * 1000).rounded())
            return String(format: "[%02d:%02d.%03d]", ms / 60_000, ms / 1000 % 60, ms % 1000)
        }

        var lines: [String] = []
        var phrase = ""
        var start = 0.0, end = 0.0
        func flush(until next: Double) {
            guard !phrase.isEmpty else { return }
            lines.append(stamp(start) + phrase)
            if next - end >= 2 { lines.append(stamp(end)) }
            phrase = ""
        }

        for item in words {
            let text = item.word.split(whereSeparator: \.isWhitespace).joined(separator: " ")
            guard !text.isEmpty, item.start >= start, item.start < duration, item.start < 6_000_000,
                  item.end.isFinite, item.end > item.start else { continue }
            if item.start - end >= 0.8 || item.start - start >= 5 || phrase.count + text.count > 42
                || phrase.last.map({ ".!?;。！？".contains($0) }) == true {
                flush(until: item.start)
            }
            if phrase.isEmpty { start = item.start }
            else if !",.!?;:".contains(text) { phrase += " " }
            phrase += text
            end = min(item.end, duration)
        }
        flush(until: duration)
        guard !lines.isEmpty else { throw TranscriptionError.noWords }
        return lines.joined(separator: "\n")
    }
}
