import AVFoundation
import Foundation
import Testing
@testable import GuitarCompanionCore

private func analysis(bpm: Double = 120, firstBeat: Double = 0.5) -> SongAnalysis {
    SongAnalysis(stemsFolder: "stems/a", detectedBPM: bpm, bpmConfidence: 0.9, detectedFirstBeat: firstBeat,
                 detectedKey: MusicalKey(tonic: 7, isMinor: false), keyConfidence: 0.8,
                 chords: [ChordSegment(start: 0, end: 2, chord: Chord(root: 7, isMinor: false), confidence: 0.7),
                          ChordSegment(start: 2, end: 4, chord: Chord(root: 0, isMinor: false), confidence: 0.6)])
}

@Suite struct SongAnalysisTests {
    @Test func userCorrectionsWinOverDetection() {
        var a = analysis()
        #expect(a.bpm == 120 && a.key == MusicalKey(tonic: 7, isMinor: false))
        a.bpmOverride = 60
        a.keyOverride = MusicalKey(tonic: 4, isMinor: true)
        a.firstBeatOverride = 0.1
        #expect(a.bpm == 60 && a.key?.shortName == "Em" && a.firstBeat == 0.1)
        a.resetCorrections()
        #expect(a.bpm == 120 && a.firstBeat == 0.5)
    }

    @Test func beatGridAndBarNumbers() {
        let a = analysis(bpm: 120, firstBeat: 0.25)
        let beats = a.beatTimes(duration: 2.3)
        #expect(beats == [0.25, 0.75, 1.25, 1.75, 2.25])
        #expect(a.isDownbeat(index: 0) && !a.isDownbeat(index: 1) && a.isDownbeat(index: 4))
    }

    @Test func settingBeatOneAtATimeKeepsTheTempo() {
        var a = analysis(bpm: 120, firstBeat: 0.25)
        a.setBeatOne(at: 10.1)
        #expect(abs(a.firstBeat - 0.1) < 1e-9)   // 10.1 mod 0.5
        #expect(a.bpm == 120)
    }

    @Test func chordLookupByTime() {
        let a = analysis()
        #expect(a.chord(at: 1)?.chord?.name == "G")
        #expect(a.chord(at: 2)?.chord?.name == "C")
        #expect(a.chord(at: 9) == nil)
    }

    @Test func clickTrackNameChangesWithTheGrid() {
        var a = analysis()
        let original = a.clickTrackFileName
        #expect(original.hasPrefix("click-") && original.hasSuffix(".wav"))
        a.bpmOverride = 121
        #expect(a.clickTrackFileName != original)
        a.bpmOverride = nil
        #expect(a.clickTrackFileName == original)
        a.setBeatOne(at: 1.0)
        #expect(a.clickTrackFileName != original)
    }

    @Test func gridDownbeatsForTheClickTrack() {
        var a = analysis(bpm: 120, firstBeat: 0)
        a.setBeatOne(at: 1.0)                       // beat index 2 starts a bar
        let grid = a.clickGrid(duration: 3)
        #expect(grid.beats.count == 6)
        #expect(grid.downbeats == [2])
    }

    @Test func persistsWithTheSong() throws {
        var song = sampleSong()
        song.analysis = analysis()
        let decoded = try JSONDecoder().decode(Song.self, from: JSONEncoder().encode(song))
        #expect(decoded.analysis == song.analysis)
    }
}

@Suite struct TapTempoTests {
    @Test func averagesRecentTapsAndResetsAfterAPause() {
        var tap = TapTempo()
        #expect(tap.tap(at: 0) == nil)
        #expect(tap.tap(at: 0.5) == nil)          // needs three taps
        #expect(abs(tap.tap(at: 1.0)! - 120) < 0.01)
        #expect(abs(tap.tap(at: 1.52)! - 118.4) < 0.5)
        #expect(tap.tap(at: 5) == nil)            // > 2 s gap starts over
    }
}

@Suite struct AudioAnalyzerFileTests {
    @Test func analysesStemFiles() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let drums = dir.appendingPathComponent("drums.wav"), other = dir.appendingPathComponent("other.wav")
        let beat = 60.0 / 100
        try writeTone(to: drums, seconds: 12) { i, sr in
            let t = Double(i) / sr
            let phase = (t - 0.2).truncatingRemainder(dividingBy: beat)
            guard t >= 0.2, phase < 0.03 else { return 0 }
            return Float(0.8 * sin(2 * .pi * 1_000 * phase) * exp(-phase * 120))
        }
        // A minor triad pad throughout.
        try writeTone(to: other, seconds: 12) { i, sr in
            let t = Float(i) / Float(sr)
            return [57, 60, 64].map { m in 0.2 * sin(2 * .pi * 440 * pow(2, Float(m - 69) / 12) * t) }.reduce(0, +)
        }
        let result = try AudioAnalyzer.analyze(stems: [.drums: drums, .other: other], stemsFolder: "stems/x")
        #expect(abs(result.bpm - 100) < 1)
        #expect(result.chords.contains { $0.chord?.name == "Am" })
        #expect(result.key?.tonic == 9 || result.key?.tonic == 0)   // A minor / C major share the notes
        #expect(result.stemsFolder == "stems/x" && result.version == SongAnalysis.currentVersion)
    }
}
