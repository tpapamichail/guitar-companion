import Foundation
import Testing
@testable import GuitarCompanionCore

@Suite struct ChordGuideTests {
    private let d = Chord(root: 2, isMinor: false)
    private let am = Chord(root: 9, isMinor: true)

    private func song(_ segments: [ChordSegment]) -> SongAnalysis {
        SongAnalysis(stemsFolder: "job", detectedBPM: 120, bpmConfidence: 1, detectedFirstBeat: 0,
                     detectedKey: nil, keyConfidence: 0, chords: segments)
    }

    private func part(_ start: Double, _ end: Double, _ chord: Chord?) -> ChordSegment {
        ChordSegment(start: start, end: end, chord: chord, confidence: chord == am ? 0.3 : 1)
    }

    @Test(arguments: Chord.all) func shapesPlayEveryChordToneInStandardTuning(chord: Chord) throws {
        let shape = chord.guitarShape
        let tuning = [4, 9, 2, 7, 11, 4]
        try #require(shape.frets.count == 6 && shape.fingers.count == 6)
        var notes = [Int]()
        for i in tuning.indices {
            if let fret = shape.frets[i] {
                notes.append((tuning[i] + fret) % 12)
                if fret > 0 {
                    #expect((shape.firstFret..<(shape.firstFret + 4)).contains(fret))
                    #expect((1...4).contains(shape.fingers[i] ?? 0))
                    continue
                }
                #expect(fret == 0)
            }
            #expect(shape.fingers[i] == nil)
        }
        #expect(notes.first == chord.root)
        #expect(Set(notes) == Set(chord.pitchClasses))
        for finger in 1...4 {
            let positions = tuning.indices.filter { shape.fingers[$0] == finger }
            if positions.count > 1 {
                #expect(shape.barre == positions.first!...positions.last!)
                for i in positions { #expect(shape.frets[i] == shape.firstFret) }
            }
        }
    }

    @Test func openAndBarreFingeringsReadFromLowEToHighE() {
        #expect(am.guitarShape.frets == [nil, 0, 2, 2, 1, 0])
        #expect(am.guitarShape.fingers == [nil, nil, 2, 3, 1, nil])
        #expect(am.guitarShape.barre == nil)
        #expect(d.guitarShape.frets == [nil, nil, 0, 2, 3, 2])
        #expect(d.guitarShape.fingers == [nil, nil, nil, 1, 3, 2])
        let cm = am.transposed(by: 3).guitarShape
        #expect(cm.firstFret == 3)
        #expect(cm.barre == 1...5)
        #expect(cm.frets == [nil, 3, 5, 5, 4, 3])
    }

    @Test func approachFollowsSongTimeAndSecondsFollowPlaybackRate() throws {
        var a = song([part(0, 5, d), part(5, 7, am)])
        #expect(a.chordGuide(at: 1).progress == 0)
        let cue = a.chordGuide(at: 4.5, rate: 0.5, transpose: 3)
        #expect(cue.current?.chord.name == "F")
        #expect(cue.next?.chord.name == "Cm")
        #expect(cue.next?.isUncertain == true)
        #expect(cue.progress == 0.75)
        #expect(cue.secondsRemaining == 1)
        #expect(a.chordGuide(at: 4.999).progress > 0.999)
        let hit = a.chordGuide(at: 5)
        #expect(hit.isOnset && hit.current?.chord == am)
        #expect(hit.next == nil && hit.secondsRemaining == nil)
        #expect(!a.chordGuide(at: 5.3).isOnset)
        a.bpmOverride = 60
        #expect(a.chordGuide(at: 4.5).progress == 0.875)
    }

    @Test func silenceAndReentryAreNotTreatedAsAHeldChord() {
        let a = song([part(0, 1, d), part(1, 2, d), part(2, 3, nil), part(3, 4, d)])
        #expect(a.chordGuide(at: 0.5).secondsRemaining == 2.5)
        #expect(!a.chordGuide(at: 1).isOnset)
        #expect(a.chordGuide(at: 2.5).current == nil)
        #expect(a.chordGuide(at: 2.5).next?.chord == d)
        #expect(a.chordGuide(at: 3).isOnset)
        #expect(a.chordGuide(at: 4).next == nil)
        #expect(song([]).chordGuide(at: 0).current == nil)
    }

    @Test func loopTargetsTheAudibleEntryIncludingPartialChordsAndRests() throws {
        let a = song([part(0, 2, d), part(2, 4, am), part(4, 6, d)])
        let loop = try #require(LoopRegion(start: 1, end: 3.5))
        let cue = a.chordGuide(at: 3, loop: loop)
        #expect(cue.next?.chord == d && cue.secondsRemaining == 0.5)
        #expect(a.chordGuide(at: 1.01, loop: loop).isOnset)
        let same = a.chordGuide(at: 3.5, loop: LoopRegion(start: 2.5, end: 4))
        #expect(same.next == nil && same.secondsRemaining == nil)
        let rest = song([part(0, 2, nil), part(2, 3, am), part(3, 4, d)])
        let wrapped = rest.chordGuide(at: 3.25, loop: loop)
        #expect(wrapped.next?.chord == am && wrapped.secondsRemaining == 1.25)
        let held = try #require(LoopRegion(start: 1, end: 5))
        #expect(a.chordGuide(at: 4.5, loop: held).secondsRemaining == 1.5)
        #expect(!a.chordGuide(at: 1, loop: held).isOnset)
    }

    @Test func countInTargetsTheFirstAudibleChordEvenAfterSeeking() {
        let a = song([part(0, 2, nil), part(2, 5, am), part(5, 9, d)])
        let cue = a.chordGuide(at: 3, rate: 0.5, leadIn: 1)
        #expect(cue.current == nil && cue.next?.chord == am)
        #expect(cue.secondsRemaining == 2 && cue.progress == 0.5)
        #expect(!cue.isOnset)
        #expect(a.chordGuide(at: 1, leadIn: 0.5).secondsRemaining == 1.5)
    }
}
