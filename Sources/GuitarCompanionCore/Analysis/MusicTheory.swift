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

/// A chord symbol, with an optional bass note independent of the harmony.
public struct Chord: Codable, Hashable, Sendable {
    public enum Quality: String, Codable, CaseIterable, Sendable {
        case major = "", minor = "m", dominantSeventh = "7", majorSeventh = "maj7", minorSeventh = "m7"
        case sus2, sus4

        var intervals: [Int] {
            switch self {
            case .major: [0, 4, 7]
            case .minor: [0, 3, 7]
            case .dominantSeventh: [0, 4, 7, 10]
            case .majorSeventh: [0, 4, 7, 11]
            case .minorSeventh: [0, 3, 7, 10]
            case .sus2: [0, 2, 7]
            case .sus4: [0, 5, 7]
            }
        }
    }

    public let root: Int
    public let quality: Quality
    public let bass: Int?
    public var isMinor: Bool { quality == .minor || quality == .minorSeventh }

    public init(root: Int, isMinor: Bool) {
        self.init(root: root, quality: isMinor ? .minor : .major)
    }

    public init(root: Int, quality: Quality, bass: Int? = nil) {
        self.root = (root % 12 + 12) % 12
        self.quality = quality
        let note = bass.map { ($0 % 12 + 12) % 12 }
        self.bass = note == self.root ? nil : note
    }

    private enum CodingKeys: CodingKey { case root, quality, bass }
    private enum LegacyKeys: CodingKey { case isMinor }

    public init(from decoder: Decoder) throws {
        let values = try decoder.container(keyedBy: CodingKeys.self)
        let root = try values.decode(Int.self, forKey: .root)
        if let quality = try values.decodeIfPresent(Quality.self, forKey: .quality) {
            self.init(root: root, quality: quality, bass: try values.decodeIfPresent(Int.self, forKey: .bass))
        } else {
            let legacy = try decoder.container(keyedBy: LegacyKeys.self)
            self.init(root: root, isMinor: try legacy.decode(Bool.self, forKey: .isMinor))
        }
    }

    public var name: String {
        PitchNames.name(root) + quality.rawValue + (bass.map { "/" + PitchNames.name($0) } ?? "")
    }

    public func transposed(by semitones: Int) -> Chord {
        Chord(root: root + semitones, quality: quality, bass: bass.map { $0 + semitones })
    }

    /// The upper harmony, excluding any independent bass note.
    public var pitchClasses: [Int] { quality.intervals.map { (root + $0) % 12 } }

    public static let all = (0..<12).flatMap { root in
        Quality.allCases.map { Chord(root: root, quality: $0) }
    }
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

extension Chord {
    /// An optional reading of the displayed chord. The chart symbol stays
    /// unchanged, including in saved data and during transposition.
    public func secondaryName(in locale: Locale) -> String? {
        guard locale.language.languageCode == "el" else { return nil }
        let notes = ["ντο", "ντο♯", "ρε", "μι♭", "μι", "φα", "φα♯", "σολ", "λα♭", "λα", "σι♭", "σι"]
        let suffix = switch quality {
        case .major: ""
        case .minor: " μινόρε"
        case .minorSeventh: " μινόρε 7"
        default: " " + quality.rawValue
        }
        return notes[root] + suffix + (bass.map { "/" + notes[$0] } ?? "")
    }
}
