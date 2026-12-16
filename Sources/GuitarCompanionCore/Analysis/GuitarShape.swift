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
        if bass != nil { return compactShape }
        switch (root, quality) {
        case (7, .dominantSeventh): return GuitarShape([3, 2, 0, 0, 0, 1], [3, 2, nil, nil, nil, 1])
        case (0, .majorSeventh): return GuitarShape([nil, 3, 2, 0, 0, 0], [nil, 3, 2, nil, nil, nil])
        case (9, .minorSeventh): return GuitarShape([nil, 0, 2, 0, 1, 0], [nil, nil, 2, nil, 1, nil])
        case (2, .sus2): return GuitarShape([nil, nil, 0, 2, 3, 0], [nil, nil, nil, 1, 3, nil])
        case (2, .sus4): return GuitarShape([nil, nil, 0, 2, 3, 3], [nil, nil, nil, 1, 3, 4])
        case (_, .major), (_, .minor): break
        default: return compactShape
        }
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

    /// Find a compact voicing with one string per note. The bass goes first.
    /// For five distinct pitches, leave out the fifth to keep four fingers.
    private var compactShape: GuitarShape {
        let tuning = [40, 45, 50, 55, 59, 64]
        let low = bass ?? root
        var upper = pitchClasses.filter { $0 != low }
        if upper.count == 4 { upper.removeAll { $0 == (root + 7) % 12 } }
        var frets = [Int?](repeating: nil, count: 6)
        var best: [Int?] = []
        var bestCost = Int.max

        func search(from start: Int, notes: [Int], minFret: Int, maxFret: Int, gaps: Int) {
            if notes.isEmpty {
                let stretch = max(0, maxFret - minFret)
                let cost = maxFret + 2 * stretch + 3 * gaps
                if cost < bestCost { bestCost = cost; best = frets }
                return
            }
            for string in start...(6 - notes.count) {
                for note in notes where start > 0 || note == low {
                    let first = (note - tuning[string] % 12 + 12) % 12
                    for fret in stride(from: first, through: 17, by: 12) {
                        let lo = fret == 0 ? minFret : min(minFret, fret)
                        let hi = max(maxFret, fret)
                        guard hi - lo <= 3, hi < bestCost else { continue }
                        // Open strings above a high fretted bass can sound lower.
                        if start > 0, fret == 0, let bassString = frets.firstIndex(where: { $0 != nil }),
                           tuning[string] <= tuning[bassString] + frets[bassString]! { continue }
                        frets[string] = fret
                        search(from: string + 1, notes: notes.filter { $0 != note }, minFret: lo, maxFret: hi,
                               gaps: gaps + (start == 0 ? 0 : string - start))
                        frets[string] = nil
                    }
                }
            }
        }
        search(from: 0, notes: [low] + upper, minFret: 18, maxFret: 0, gaps: 0)
        // Every supported combination has a solution in the first 17 frets.
        let pressed = best.indices.filter { (best[$0] ?? 0) > 0 }.sorted { best[$0]! < best[$1]! }
        var fingers = [Int?](repeating: nil, count: 6)
        for (index, string) in pressed.enumerated() { fingers[string] = index + 1 }
        let first = (best.compactMap { $0 }.max() ?? 0) <= 4 ? 1 : best[pressed[0]]!
        return GuitarShape(best, fingers, firstFret: first)
    }
}
