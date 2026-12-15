import Foundation

/// Canonical stem identifiers shared with the worker protocol.
public enum StemKind: String, Codable, CaseIterable, Sendable, CodingKeyRepresentable, Comparable {
    case vocals, instrumental, drums, bass, guitar, piano, other

    /// Display / mixer order.
    public static func < (lhs: StemKind, rhs: StemKind) -> Bool {
        allCases.firstIndex(of: lhs)! < allCases.firstIndex(of: rhs)!
    }
}

/// Separation modes. A model declares exactly one.
public enum SeparationMode: String, Codable, Sendable {
    case vocals     // vocals + instrumental
    case band4      // vocals, drums, bass, other
    case band6      // vocals, drums, bass, guitar, piano, other
}

public enum QualityTier: String, Codable, CaseIterable, Sendable {
    case fast, balanced, max, studio
}
