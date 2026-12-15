import Foundation

/// Tempo, beat grid, key and chords of a song: detected values plus the
/// user's corrections, which always win.
public struct SongAnalysis: Codable, Hashable, Sendable {
    /// Bump when the algorithms change so stored results are recomputed.
    public static let currentVersion = 1

    public var version: Int
    /// Stems folder the analysis was computed from (re-separating invalidates it).
    public var stemsFolder: String
    public var detectedBPM: Double
    public var bpmConfidence: Double
    public var detectedFirstBeat: Double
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
    public var firstBeat: Double { firstBeatOverride ?? detectedFirstBeat }
    public var key: MusicalKey? { keyOverride ?? detectedKey }
    public var beatPeriod: Double { 60 / bpm }
    public var hasCorrections: Bool { bpmOverride != nil || firstBeatOverride != nil || keyOverride != nil }

    public mutating func resetCorrections() {
        bpmOverride = nil
        firstBeatOverride = nil
        keyOverride = nil
        barOffset = 0
    }

    /// Moves the grid so a beat falls on `time` and makes it beat one of a bar; the tempo is kept.
    public mutating func setBeatOne(at time: Double) {
        var first = time.truncatingRemainder(dividingBy: beatPeriod)
        if first < 0 { first += beatPeriod }
        firstBeatOverride = first
        let index = Int(((time - first) / beatPeriod).rounded())
        barOffset = beatsPerBar > 0 ? index % beatsPerBar : 0
    }

    /// Index of the first grid beat that starts a bar.
    public var barOffset: Int = 0

    public func beatTimes(duration: Double) -> [Double] {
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
        return "click-\(String(hash, radix: 16)).wav"
    }

    public func chord(at time: Double) -> ChordSegment? {
        chords.first { time >= $0.start && time < $0.end }
    }
}

extension SongAnalysis {
    public func practiceBPM(rate: Float) -> Double { bpm * Double(rate) }

    /// The next distinct harmony that will actually play, including wrapping at B.
    public func nextChord(after time: Double, loop: LoopRegion?) -> ChordSegment? {
        let current = chord(at: time)?.chord
        func different(_ segment: ChordSegment) -> Bool { segment.chord != nil && segment.chord != current }
        if let next = chords.first(where: { $0.start > time && $0.start < (loop?.end ?? .infinity) && different($0) }) {
            return next
        }
        guard let loop else { return nil }
        return chords.first { $0.end > loop.start && $0.start < loop.end && different($0) }
    }
}

extension ChordSegment {
    public var isUncertain: Bool { chord != nil && confidence < 0.5 }
}
