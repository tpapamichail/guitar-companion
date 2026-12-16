import Foundation
import Testing
@testable import GuitarCompanionCore

@Suite struct ExtendedChordTests {
    @Test func legacyTriadsDecodeAndNewQualitiesRoundTrip() throws {
        let decoder = JSONDecoder()
        let legacy = Data(#"{"root":9,"isMinor":true}"#.utf8)
        #expect(try decoder.decode(Chord.self, from: legacy).name == "Am")
        let chord = Chord(root: 0, quality: .majorSeventh, bass: 4)
        #expect(chord.name == "Cmaj7/E")
        #expect(chord.pitchClasses == [0, 4, 7, 11])
        #expect(chord.transposed(by: -2).name == "Bbmaj7/D")
        #expect(Chord(root: 0, quality: .minorSeventh, bass: 12).name == "Cm7")
        #expect(try decoder.decode(Chord.self, from: JSONEncoder().encode(chord)) == chord)
        #expect(Chord.all.count == 84)
    }

    @Test func guideAndLyricsTransposeBothNotes() {
        let chord = Chord(root: 7, quality: .dominantSeventh, bass: 11)
        let segment = ChordSegment(start: 0, end: 2, chord: chord, confidence: 1)
        let song = SongAnalysis(stemsFolder: "test", detectedBPM: 100, bpmConfidence: 1, detectedFirstBeat: 0,
                                detectedKey: nil, keyConfidence: 0, chords: [segment])
        #expect(song.chordGuide(at: 1, transpose: 2).current?.chord.name == "A7/C#")
        let lines = Lyrics("[00:00]One").songbook(chords: [segment], duration: 2, transpose: 2)
        #expect(lines.first?.words.first?.chords == ["A7/C#"])
    }

    @Test func slashShapesKeepTheBassAndDefiningTones() {
        for chord in Chord.all {
            for bass in 0..<12 where bass != chord.root {
                let slash = Chord(root: chord.root, quality: chord.quality, bass: bass)
                let shape = slash.guitarShape
                let notes = zip([40, 45, 50, 55, 59, 64], shape.frets).compactMap { midi, fret in
                    fret.map { midi + $0 }
                }
                #expect(notes.min().map { $0 % 12 } == bass, "\(slash.name)")
                var required = Set(chord.pitchClasses + [bass])
                if required.count == 5 { required.remove((chord.root + 7) % 12) }
                #expect(Set(notes.map { $0 % 12 }) == required, "\(slash.name)")
                let fingers = shape.fingers.compactMap { $0 }
                #expect(fingers.count <= 4 && Set(fingers).count == fingers.count)
                #expect(shape.frets.compactMap { $0 }.allSatisfy {
                    $0 == 0 || (shape.firstFret..<(shape.firstFret + 4)).contains($0)
                })
            }
        }
    }
}
