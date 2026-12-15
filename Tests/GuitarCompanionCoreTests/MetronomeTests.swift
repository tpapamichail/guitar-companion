import AVFoundation
import Foundation
import Testing
@testable import GuitarCompanionCore

/// Times (s) where the signal's 5 ms RMS first rises above `threshold` after silence.
private func onsets(_ b: AVAudioPCMBuffer, threshold: Float = 0.05) -> [Double] {
    let x = b.floatChannelData![0], sr = b.format.sampleRate
    let win = Int(0.005 * sr)
    var result: [Double] = [], active = false
    var i = 0
    while i + win < Int(b.frameLength) {
        var sum: Float = 0
        for j in i..<(i + win) { sum += x[j] * x[j] }
        let loud = (sum / Float(win)).squareRoot() > threshold
        if loud && !active { result.append(Double(i) / sr) }
        active = loud
        i += win
    }
    return result
}

@Suite struct ClickTrackTests {
    @Test func writesClicksOnTheBeatGrid() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let url = dir.appendingPathComponent("click.wav")
        try ClickTrack.write(to: url, beats: [0.25, 0.75, 1.25], downbeats: [0], frames: 88_200, sampleRate: 44_100)
        let file = try AVAudioFile(forReading: url)
        #expect(file.length == 88_200)
        let b = AVAudioPCMBuffer(pcmFormat: file.processingFormat, frameCapacity: 88_200)!
        try file.read(into: b)
        let found = onsets(b)
        #expect(found.count == 3)
        for (a, e) in zip(found, [0.25, 0.75, 1.25]) { #expect(abs(a - e) < 0.006) }
    }
}

@MainActor
@Suite struct MetronomePlaybackTests {
    func player(_ dir: URL, stemTone: Bool) throws -> MultitrackPlayer {
        let stem = dir.appendingPathComponent("guitar.wav")
        try writeTone(to: stem, seconds: 4) { i, sr in stemTone ? 0.3 * sin(2 * .pi * 220 * Float(i) / Float(sr)) : 0 }
        let click = dir.appendingPathComponent("click.wav")
        try ClickTrack.write(to: click, beats: Array(stride(from: 0.25, to: 4, by: 0.5)), downbeats: [0],
                             frames: 4 * 44_100, sampleRate: 44_100)
        let p = try MultitrackPlayer(offlineRendering: true)
        try p.load(stems: [.guitar: stem])
        try p.setClickTrack(click)
        return p
    }

    @Test func metronomeClicksStayOnTheGridAfterASeek() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let p = try player(dir, stemTone: false)
        p.metronomeEnabled = true
        p.seek(to: 1.0)
        p.play()
        let found = onsets(try p.renderOffline(seconds: 1.3))
        // Beats at 1.25, 1.75 and 2.25 s → 0.25, 0.75 and 1.25 s into the render.
        #expect(found.count == 3)
        for (a, e) in zip(found, [0.25, 0.75, 1.25]) { #expect(abs(a - e) < 0.02, "onset \(a)") }
    }

    @Test func disabledMetronomeIsSilent() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let p = try player(dir, stemTone: false)
        p.metronomeEnabled = false
        p.play()
        #expect(onsets(try p.renderOffline(seconds: 1.5)).isEmpty)
    }

    @Test func countInPlaysBeatsBeforeTheSongStarts() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let p = try player(dir, stemTone: true)
        p.metronomeEnabled = false
        p.countIn = CountIn(beats: 4, bpm: 120)
        p.seek(to: 1.0)
        p.play()
        let a = SongAnalysis(stemsFolder: "job", detectedBPM: 120, bpmConfidence: 1, detectedFirstBeat: 0,
                             detectedKey: nil, keyConfidence: 0, chords: [
                                ChordSegment(start: 0, end: 3, chord: Chord(root: 9, isMinor: true), confidence: 1)
                             ])
        let first = try p.renderOffline(seconds: 1.0)
        let cue = p.chordGuide(for: a, transpose: 0)
        #expect(cue.current == nil && cue.next?.chord.name == "Am")
        #expect(abs((cue.secondsRemaining ?? 0) - 1) < 0.01)
        #expect(abs(p.currentTime - 1.0) < 0.001)           // still counting in
        #expect(onsets(first, threshold: 0.05).count == 2)   // clicks at 0 and 0.5 s
        _ = try p.renderOffline(seconds: 1.5)
        #expect(p.chordGuide(for: a, transpose: 0).current?.chord.name == "Am")
        #expect(abs(p.currentTime - 1.5) < 0.02)             // song started at 2.0 s
    }

    @Test func refreshingTheSameClickFileDoesNotSkipTheCountIn() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let p = try player(dir, stemTone: false)
        p.countIn = CountIn(beats: 4, bpm: 120)
        p.play()
        _ = try p.renderOffline(seconds: 0.25)
        try p.setClickTrack(dir.appendingPathComponent("click.wav"))
        _ = try p.renderOffline(seconds: 1)
        #expect(p.currentTime == 0)
        _ = try p.renderOffline(seconds: 1)
        #expect(abs(p.currentTime - 0.25) < 0.02)
    }

    @Test func guideTracksRateSeekPauseAndAudioLoopWrap() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let p = try player(dir, stemTone: false)
        let a = SongAnalysis(stemsFolder: "job", detectedBPM: 120, bpmConfidence: 1, detectedFirstBeat: 0,
                             detectedKey: nil, keyConfidence: 0, chords: [
                                ChordSegment(start: 0, end: 2, chord: Chord(root: 2, isMinor: false), confidence: 1),
                                ChordSegment(start: 2, end: 4, chord: Chord(root: 9, isMinor: true), confidence: 1)
                             ])
        p.loop = LoopRegion(start: 1.25, end: 3)
        p.rate = 0.5
        p.seek(to: 2.5)
        p.play()
        _ = try p.renderOffline(seconds: 0.8)
        let before = p.chordGuide(for: a, transpose: 0)
        #expect(before.current?.chord.name == "Am" && before.next?.chord.name == "D")
        #expect(abs((before.secondsRemaining ?? 0) - 0.2) < 0.01)
        _ = try p.renderOffline(seconds: 0.25)
        let after = p.chordGuide(for: a, transpose: 0)
        #expect(after.isOnset && after.current?.chord.name == "D")
        p.pause()
        p.seek(to: 1.75)
        let paused = p.chordGuide(for: a, transpose: 1)
        #expect(paused.next?.chord.name == "Bbm" && paused.secondsRemaining == 0.5)
    }

    @Test func songAudioStartsExactlyAfterTheCountIn() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let p = try player(dir, stemTone: true)
        p.metronomeEnabled = false
        p.clickVolume = 0                                    // only the stem is audible
        p.countIn = CountIn(beats: 2, bpm: 120)
        p.play()
        let out = try p.renderOffline(seconds: 2)
        #expect(abs((onsets(out, threshold: 0.1).first ?? -1) - 1.0) < 0.02)
    }
}

extension MetronomePlaybackTests {
    private var grid: SongAnalysis {
        SongAnalysis(stemsFolder: "job", detectedBPM: 120, bpmConfidence: 1, detectedFirstBeat: 0.25,
                     detectedKey: nil, keyConfidence: 0, chords: [])
    }

    @Test func visualClickFollowsAudioIncludingMuteSpeedLoopAndPause() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let p = try player(dir, stemTone: false)
        p.rate = 0.5
        p.loop = LoopRegion(start: 0, end: 1)
        p.play()
        #expect(p.metronomeBeat(for: grid) == nil)
        p.metronomeEnabled = true
        p.clickVolume = 0
        _ = try p.renderOffline(seconds: 0.4)
        #expect(p.metronomeBeat(for: grid) == nil)
        _ = try p.renderOffline(seconds: 0.12)
        let first = try #require(p.metronomeBeat(for: grid))
        #expect(first.number == 1 && first.isDownbeat && first.pulse > 0.7)
        _ = try p.renderOffline(seconds: 0.25)
        #expect(p.metronomeBeat(for: grid)?.pulse == 0)
        _ = try p.renderOffline(seconds: 0.75)
        #expect(p.metronomeBeat(for: grid)?.number == 2)
        _ = try p.renderOffline(seconds: 1)
        #expect(p.metronomeBeat(for: grid)?.number == 1)
        p.metronomeEnabled = false
        #expect(p.metronomeBeat(for: grid) == nil)
        p.metronomeEnabled = true
        p.pause()
        #expect(p.metronomeBeat(for: grid) == nil)
    }

    @Test func visualClickUsesCorrectedDownbeatAndBarLength() throws {
        var a = grid
        a.beatsPerBar = 3
        a.bpmOverride = 60
        a.setBeatOne(at: 2.25)
        #expect(a.metronomeBeat(at: 0.25)?.number == 2)
        #expect(a.metronomeBeat(at: 2.25)?.isDownbeat == true)
        #expect(a.metronomeBeat(at: 4.25)?.number == 3)
        #expect(a.metronomeBeat(at: 5.25)?.number == 1)
        #expect(a.metronomeBeat(at: 2.35, rate: 1.5)!.pulse > a.metronomeBeat(at: 2.35, rate: 0.5)!.pulse)
    }

    @Test func twoBarCountInShowsAndAccentsEachBarEvenWithSongClickOff() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let p = try player(dir, stemTone: false)
        p.countIn = CountIn(beats: 8, bpm: 120)
        p.seek(to: 1.5)
        p.play()
        let first = try #require(p.metronomeBeat(for: grid))
        #expect(first.isCountingIn && first.number == 1)
        let audio = try p.renderOffline(seconds: 2.02)
        let secondBar = try #require(p.metronomeBeat(for: grid))
        #expect(secondBar.isCountingIn && secondBar.isDownbeat)
        let samples = audio.floatChannelData![0]
        // The output chain can shift phase. Check the click frequencies.
        func strength(_ hz: Double, at start: Int) -> Double {
            var real = 0.0, imaginary = 0.0
            for i in 0..<882 {
                let angle = Double(i) * 2 * .pi * hz / 44_100
                real += Double(samples[start + i]) * cos(angle)
                imaginary += Double(samples[start + i]) * sin(angle)
            }
            return hypot(real, imaginary)
        }
        for start in [0, 88_200] {
            #expect(strength(1600, at: start) > strength(1000, at: start))
        }
        #expect(strength(1000, at: 22_050) > strength(1600, at: 22_050))
        _ = try p.renderOffline(seconds: 1.5)
        #expect(p.metronomeBeat(for: grid)?.number == 4)
        _ = try p.renderOffline(seconds: 0.6)
        #expect(p.metronomeBeat(for: grid) == nil)
    }

    @Test func adaptiveClickFollowsTheIrregularGridAfterSeeking() throws {
        let dir = try makeTempDir()
        defer { try? FileManager.default.removeItem(at: dir) }
        let p = try player(dir, stemTone: false)
        var a = grid
        a.detectedBeats = [0.25, 0.75, 1.25, 1.7, 2.1, 2.5, 2.9, 3.3, 3.7]
        let url = dir.appendingPathComponent(a.clickTrackFileName)
        let partial = url.appendingPathExtension("partial")
        let clicks = a.clickGrid(duration: p.duration)
        try ClickTrack.write(to: partial, beats: clicks.beats, downbeats: clicks.downbeats,
                             frames: p.length, sampleRate: p.sampleRate)
        try FileManager.default.moveItem(at: partial, to: url)
        try p.setClickTrack(url)
        p.metronomeEnabled = true
        p.seek(to: 1)
        p.play()
        let found = onsets(try p.renderOffline(seconds: 1.12))
        #expect(found.count == 3)
        for (t, expected) in zip(found, [0.25, 0.7, 1.1]) { #expect(abs(t - expected) < 0.02) }
        let light = try #require(p.metronomeBeat(for: a))
        #expect(light.number == 1 && light.pulse > 0.75)
    }

    @Test func countInAndDisplayedTempoUseTheLoopEntryTempo() throws {
        let dir = try makeTempDir()
        defer { try? FileManager.default.removeItem(at: dir) }
        let p = try player(dir, stemTone: false)
        var a = grid
        a.detectedBeats = [0.25, 0.75, 1.25, 1.75, 2.15, 2.55, 2.95, 3.35, 3.75]
        #expect(abs(a.practiceBPM(rate: 0.5, at: 1.75) - 75) < 0.01)
        p.countIn = CountIn(bars: 1, analysis: a)
        p.loop = LoopRegion(start: 1.75, end: 3.8)
        p.play()
        let found = onsets(try p.renderOffline(seconds: 1.22))
        #expect(found.count == 4)
        for (t, expected) in zip(found, [0.0, 0.4, 0.8, 1.2]) { #expect(abs(t - expected) < 0.02) }
        let light = try #require(p.metronomeBeat(for: a))
        #expect(light.number == 4 && light.pulse > 0.75 && light.isCountingIn)
        _ = try p.renderOffline(seconds: 0.48)
        #expect(abs(p.currentTime - 1.85) < 0.02)
        a.bpmOverride = 90
        #expect(a.practiceBPM(rate: 1, at: 1.75) == 90)
    }
}

extension ClickTrackTests {
    @Test func renderedGroupAccentsAreBetweenDownbeatsAndOrdinaryClicks() throws {
        let dir = try makeTempDir()
        defer { try? FileManager.default.removeItem(at: dir) }
        let url = dir.appendingPathComponent("groups.wav")
        try ClickTrack.write(to: url, beats: [0, 0.25, 0.5], downbeats: [0], groups: [2],
                             frames: 44100, sampleRate: 44100)
        let first = try audioLevelDB(url, 0, 0.02)
        let plain = try audioLevelDB(url, 0.25, 0.27)
        let group = try audioLevelDB(url, 0.5, 0.52)
        #expect(first > group && group > plain)
    }
}

extension MetronomePlaybackTests {
    @Test func compoundCountInLightsAndSoundShareTheSameSubdivision() throws {
        let dir = try makeTempDir()
        defer { try? FileManager.default.removeItem(at: dir) }
        let p = try player(dir, stemTone: false)
        var song = grid
        song.detectedMeter = MeterEstimate(meter: .sixEight, offset: 0, division: 3, confidence: 1)
        p.countIn = CountIn(bars: 1, analysis: song)
        p.play()
        let audio = try p.renderOffline(seconds: 0.52)
        let clicks = onsets(audio)
        #expect(clicks.count == 4)
        for (i, time) in clicks.enumerated() {
            #expect(abs(time - Double(i) / 6) < 0.015)
        }
        let light = try #require(p.metronomeBeat(for: song))
        #expect(light.number == 4 && light.pulse > 0.75 && light.isCountingIn)
        _ = try p.renderOffline(seconds: 0.58)
        #expect(abs(p.currentTime - 0.1) < 0.02)
    }
}
