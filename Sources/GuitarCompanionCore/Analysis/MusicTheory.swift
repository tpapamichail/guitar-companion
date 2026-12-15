import Foundation

/// Pitch-class spelling used throughout the app (common guitar-chart spellings).
public enum PitchNames {
    public static let names = ["C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"]
    public static func name(_ pitchClass: Int) -> String { names[((pitchClass % 12) + 12) % 12] }
}

public struct MusicalKey: Codable, Hashable, Sendable {
    /// 0 = C … 11 = B.
    public var tonic: Int
    public var isMinor: Bool

    public init(tonic: Int, isMinor: Bool) {
        self.tonic = ((tonic % 12) + 12) % 12
        self.isMinor = isMinor
    }

    public var shortName: String { PitchNames.name(tonic) + (isMinor ? "m" : "") }
    public var name: String { PitchNames.name(tonic) + (isMinor ? " minor" : " major") }

    public func transposed(by semitones: Int) -> MusicalKey { MusicalKey(tonic: tonic + semitones, isMinor: isMinor) }

    public static let all: [MusicalKey] = (0..<12).flatMap { [MusicalKey(tonic: $0, isMinor: false), MusicalKey(tonic: $0, isMinor: true)] }
}

/// A major or minor triad.
public struct Chord: Codable, Hashable, Sendable {
    public var root: Int
    public var isMinor: Bool

    public init(root: Int, isMinor: Bool) {
        self.root = ((root % 12) + 12) % 12
        self.isMinor = isMinor
    }

    public var name: String { PitchNames.name(root) + (isMinor ? "m" : "") }
    public func transposed(by semitones: Int) -> Chord { Chord(root: root + semitones, isMinor: isMinor) }

    /// Pitch classes of the triad.
    public var pitchClasses: [Int] { [root, root + (isMinor ? 3 : 4), root + 7].map { $0 % 12 } }

    public static let all: [Chord] = (0..<12).flatMap { [Chord(root: $0, isMinor: false), Chord(root: $0, isMinor: true)] }
}

public struct ChordSegment: Codable, Hashable, Sendable {
    public var start: Double
    public var end: Double
    /// nil = no chord (silence or no clear harmony).
    public var chord: Chord?
    /// 0…1, how clearly this chord beat the alternatives.
    public var confidence: Double

    public init(start: Double, end: Double, chord: Chord?, confidence: Double) {
        self.start = start
        self.end = end
        self.chord = chord
        self.confidence = confidence
    }
}
