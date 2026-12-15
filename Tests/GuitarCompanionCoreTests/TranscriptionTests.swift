import Foundation
import Testing
@testable import GuitarCompanionCore

@Suite(.timeLimit(.minutes(1))) struct TranscriptionTests {
    @Test func turnsWordTimesIntoSyncedPhrasesAndInstrumentalGaps() throws {
        let words = [
            TranscribedWord(word: " First", start: 1.255, end: 1.6),
            TranscribedWord(word: "line.", start: 1.7, end: 2),
            TranscribedWord(word: "Next", start: 2.2, end: 2.9),
            TranscribedWord(word: "Again", start: 63.5, end: 64)
        ]
        let lrc = try Lyrics.transcribed(words, duration: 80)
        let lyrics = Lyrics(lrc)
        #expect(lyrics.lines.map(\.text) == ["First line.", "Next", "", "Again", ""])
        #expect(lyrics.lines.map(\.start) == [1.255, 2.2, 2.9, 63.5, 64])
        #expect(lyrics.lines[lyrics.index(at: 35)!].text.isEmpty)
    }

    @Test func rejectsMissingWordTimesAndOutOfRangeOutput() {
        let words = [TranscribedWord(word: "   ", start: 1, end: 2),
                     TranscribedWord(word: "late", start: 61, end: 63),
                     TranscribedWord(word: "broken", start: .nan, end: 3)]
        #expect(throws: TranscriptionError.noWords) { try Lyrics.transcribed(words, duration: 60) }
    }

    @Test func continuousSingingProducesReadableLines() throws {
        let words = (0..<18).map { i in
            TranscribedWord(word: "word", start: Double(i) / 4, end: Double(i + 1) / 4)
        }
        let lines = Lyrics(try Lyrics.transcribed(words, duration: 5)).lines
        #expect(lines.count > 1)
        #expect(lines.flatMap { $0.text.split(separator: " ") }.count == 18)
    }

    @Test func readsTranscribedWordsFromWorkerWithUnicodeAndSpaces() async throws {
        let client = stubClient()
        let input = URL(fileURLWithPath: "/tmp/vocals ; $.wav")
        let words = try await client.transcribe(input: input, language: "el")
        #expect(words == [TranscribedWord(word: "Κύμα", start: 2.5, end: 3)])
        await client.shutdown()
    }

    @Test func cancelledTranscriptionDoesNotLeaveAWaitingCaller() async throws {
        let client = stubClient()
        let task = Task { try await client.transcribe(input: URL(fileURLWithPath: "/tmp/slow.wav"), language: "auto") }
        try await Task.sleep(for: .milliseconds(150))
        task.cancel()
        await #expect(throws: CancellationError.self) { try await task.value }
        await client.shutdown()
    }
}
