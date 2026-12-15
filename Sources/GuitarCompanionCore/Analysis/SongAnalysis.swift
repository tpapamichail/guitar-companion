import Foundation

/// Tempo, beat grid, key and chords of a song: detected values plus the
/// user's corrections, which always win.
public struct SongAnalysis: Codable, Hashable, Sendable {
    /// Bump when the algorithms change so stored results are recomputed.
    public static let currentVersion = 2

    public var version: Int
    /// Stems folder the analysis was computed from (re-separating invalidates it).
    public var stemsFolder: String
    public var detectedBPM: Double
    public var bpmConfidence: Double
    public var detectedFirstBeat: Double
    /// Absolute source times. Absent for older analyses and weak rhythmic evidence.
    public internal(set) var detectedBeats: [Double]?
    public var detectedKey: MusicalKey?
    public var keyConfidence: Double
    public var chords: [ChordSegment]
    public var beatsPerBar: Int = 4

    public var bpmOverride: Double?
    public var firstBeatOverride: Double?
    public var keyOverride: MusicalKey?

    public init(stemsFolder: String, detectedBPM: Double, bpmConfidence: Double, detectedFirstBeat: Double,
                detectedKey: MusicalKey?, keyConfidence: Double, chords: [ChordSegment]) {
        version = Self.currentVersion
        self.stemsFolder = stemsFolder
        self.detectedBPM = detectedBPM
        self.bpmConfidence = bpmConfidence
        self.detectedFirstBeat = detectedFirstBeat
        self.detectedKey = detectedKey
        self.keyConfidence = keyConfidence
        self.chords = chords
    }

    public var bpm: Double { bpmOverride ?? detectedBPM }
    public var firstBeat: Double {
        if let map = beatMap { return map.time(map.start) }
        let first = firstBeatOverride ?? detectedFirstBeat
        guard first < 0, bpm > 0 else { return first }
        return first - floor(first / beatPeriod) * beatPeriod
    }

    var beatMap: BeatMap? {
        guard bpmOverride == nil, let detectedBeats else { return nil }
        return BeatMap(times: detectedBeats, shift: (firstBeatOverride ?? detectedFirstBeat) - detectedFirstBeat)
    }

    public var followsTempoChanges: Bool { beatMap != nil }
    public var key: MusicalKey? { keyOverride ?? detectedKey }
    public var beatPeriod: Double { 60 / bpm }
    public var hasCorrections: Bool { bpmOverride != nil || firstBeatOverride != nil || keyOverride != nil }

    /// An explicit BPM selects a steady pulse even if it matches the song average.
    public mutating func setFixedTempo(_ value: Double) {
        let clamped = min(max(value, 30), 300)
        bpmOverride = detectedBeats == nil && abs(clamped - detectedBPM) < 0.01 ? nil : clamped
    }

    public mutating func resetCorrections() {
        bpmOverride = nil
        firstBeatOverride = nil
        keyOverride = nil
        barOffset = 0
    }

    /// Moves the grid so a beat falls on `time` and makes it beat one of a bar; the tempo is kept.
    public mutating func setBeatOne(at time: Double) {
        if let map = beatMap {
            let nearest = map.nearestIndex(to: time)
            firstBeatOverride = detectedFirstBeat + (time - map.times[nearest])
            let index = nearest - (beatMap?.start ?? 0)
            barOffset = beatsPerBar > 0 ? index % beatsPerBar : 0
            return
        }
        var first = time.truncatingRemainder(dividingBy: beatPeriod)
        if first < 0 { first += beatPeriod }
        firstBeatOverride = first
        let index = Int(((time - first) / beatPeriod).rounded())
        barOffset = beatsPerBar > 0 ? index % beatsPerBar : 0
    }

    /// Index of the first grid beat that starts a bar.
    public var barOffset: Int = 0

    public func beatTimes(duration: Double) -> [Double] {
        if let map = beatMap {
            let times = map.times.dropFirst(map.start).lazy.map { $0 + map.shift }
            return Array(times.prefix { $0 < duration })
        }
        guard bpm > 0 else { return [] }
        return Array(stride(from: firstBeat, to: duration, by: beatPeriod))
    }

    public func isDownbeat(index: Int) -> Bool {
        beatsPerBar > 0 && ((index - barOffset) % beatsPerBar + beatsPerBar) % beatsPerBar == 0
    }

    /// Beats and the indices of bar starts, for rendering the metronome.
    public func clickGrid(duration: Double) -> (beats: [Double], downbeats: Set<Int>) {
        let beats = beatTimes(duration: duration)
        return (beats, Set(beats.indices.filter { isDownbeat(index: $0) }))
    }

    /// Cache file name that changes whenever the click track would sound different.
    public var clickTrackFileName: String {
        let signature = String(format: "%.4f-%.4f-%d-%d", bpm, firstBeat, beatsPerBar, barOffset)
        var hash: UInt64 = 1469598103934665603   // FNV-1a, stable across launches
        for byte in (stemsFolder + signature).utf8 { hash = (hash ^ UInt64(byte)) &* 1099511628211 }
        if let map = beatMap {
            for time in map.times {
                hash = (hash ^ time.bitPattern) &* 1099511628211
            }
            hash = (hash ^ map.shift.bitPattern) &* 1099511628211
        }
        return "click-\(String(hash, radix: 16)).wav"
    }

    public func chord(at time: Double) -> ChordSegment? {
        chords.first { time >= $0.start && time < $0.end }
    }
}

extension SongAnalysis {
    public func practiceBPM(rate: Float, at time: Double? = nil) -> Double {
        let tempo = time.flatMap { beatMap?.bpm(at: $0) } ?? bpm
        return tempo * Double(rate)
    }

    /// The next distinct harmony that will actually play, including wrapping at B.
    public func nextChord(after time: Double, loop: LoopRegion?) -> ChordSegment? {
        nextEntry(after: time, loop: loop)?.segment
    }
}

extension ChordSegment {
    public var isUncertain: Bool { chord != nil && confidence < 0.5 }
}
