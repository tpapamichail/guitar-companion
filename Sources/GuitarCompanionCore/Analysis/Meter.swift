/// Each position is a quarter note in simple meters or an eighth note in
/// compound and asymmetric meters. Group starts have a secondary accent.
public enum Meter: String, CaseIterable, Codable, Sendable {
    case twoFour, threeFour, fourFour, five32, five23
    case sixEight, seven322, seven223, seven232
    case nine2223, nine2232, nine2322, nine3222, nine333, twelveEight

    public var label: String {
        let signature = "\(units)/\(denominator)"
        guard groups.count > 1 else { return signature }
        return signature + " · " + groups.map(String.init).joined(separator: "+")
    }

    var denominator: Int {
        switch self {
        case .twoFour, .threeFour, .fourFour, .five32, .five23: 4
        default: 8
        }
    }

    public var groups: [Int] {
        switch self {
        case .twoFour: [2]
        case .threeFour: [3]
        case .fourFour: [4]
        case .five32: [3, 2]
        case .five23: [2, 3]
        case .sixEight: [3, 3]
        case .seven322: [3, 2, 2]
        case .seven223: [2, 2, 3]
        case .seven232: [2, 3, 2]
        case .nine2223: [2, 2, 2, 3]
        case .nine2232: [2, 2, 3, 2]
        case .nine2322: [2, 3, 2, 2]
        case .nine3222: [3, 2, 2, 2]
        case .nine333: [3, 3, 3]
        case .twelveEight: [3, 3, 3, 3]
        }
    }

    public var units: Int { groups.reduce(0, +) }
    public var groupStarts: Set<Int> {
        var index = 0
        return Set(groups.dropLast().map { index += $0; return index })
    }
}

/// Offset and group positions are zero-based, in notated units. The pulse
/// tracker can lock onto e.g. a dotted quarter (three eighths) in 6/8.
public struct MeterEstimate: Codable, Hashable, Sendable {
    public let meter: Meter
    public let offset: Int
    public let division: Int
    public let confidence: Double
}
