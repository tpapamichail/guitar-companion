/// One playable voicing in standard tuning, ordered from low E to high E.
public struct GuitarShape: Equatable, Sendable {
    /// A muted string has no fret. Zero means an open string.
    public let frets: [Int?]
    /// 1 = index, 2 = middle, 3 = ring, 4 = little finger.
    public let fingers: [Int?]
    public let firstFret: Int
    public let barre: ClosedRange<Int>?

    fileprivate init(_ frets: [Int?], _ fingers: [Int?], firstFret: Int = 1, barre: ClosedRange<Int>? = nil) {
        self.frets = frets
        self.fingers = fingers
        self.firstFret = firstFret
        self.barre = barre
    }
}

extension Chord {
    /// Prefer open shapes. Other triads use a movable E or A shape.
    public var guitarShape: GuitarShape {
        switch (root, isMinor) {
        case (0, false): return GuitarShape([nil, 3, 2, 0, 1, 0], [nil, 3, 2, nil, 1, nil])
        case (2, false): return GuitarShape([nil, nil, 0, 2, 3, 2], [nil, nil, nil, 1, 3, 2])
        case (2, true):  return GuitarShape([nil, nil, 0, 2, 3, 1], [nil, nil, nil, 2, 3, 1])
        case (4, false): return GuitarShape([0, 2, 2, 1, 0, 0], [nil, 2, 3, 1, nil, nil])
        case (4, true):  return GuitarShape([0, 2, 2, 0, 0, 0], [nil, 2, 3, nil, nil, nil])
        case (7, false): return GuitarShape([3, 2, 0, 0, 0, 3], [2, 1, nil, nil, nil, 3])
        case (9, false): return GuitarShape([nil, 0, 2, 2, 2, 0], [nil, nil, 1, 2, 3, nil])
        case (9, true):  return GuitarShape([nil, 0, 2, 2, 1, 0], [nil, nil, 2, 3, 1, nil])
        case (5...8, _):
            let f = root - 4
            return GuitarShape([f, f + 2, f + 2, isMinor ? f : f + 1, f, f],
                               [1, 3, 4, isMinor ? 1 : 2, 1, 1], firstFret: f, barre: 0...5)
        default:
            let f = (root + 3) % 12
            return GuitarShape([nil, f, f + 2, f + 2, isMinor ? f + 1 : f + 2, f],
                               [nil, 1, isMinor ? 3 : 2, isMinor ? 4 : 3, isMinor ? 2 : 4, 1],
                               firstFret: f, barre: 1...5)
        }
    }
}
