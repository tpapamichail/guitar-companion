/// A constant shift preserves the drummer's timing when the user moves beat one.
/// Keep the original array shared for the playhead's per-frame binary search.
struct BeatMap: Hashable, Sendable {
    let times: [Double]
    let shift: Double
    let start: Int

    init?(times: [Double], shift: Double) {
        guard times.count >= 2 else { return nil }
        self.times = times
        self.shift = shift
        start = times.firstIndex { $0 + shift >= 0 } ?? times.count
        guard start < times.count else { return nil }
    }

    func time(_ index: Int) -> Double { times[index] + shift }

    func index(at position: Double) -> Int {
        var low = start, high = times.count
        while low < high {
            let middle = (low + high) / 2
            if time(middle) <= position + 1e-9 { low = middle + 1 }
            else { high = middle }
        }
        return low - 1
    }

    /// Average up to four intervals ahead so the count-in leads into the
    /// upcoming phrase without amplifying single-hit timing fluctuations.
    func bpm(at position: Double) -> Double {
        let first = min(times.count - 2, max(start, index(at: position)))
        let last = min(times.count - 1, first + 4)
        return 60 * Double(last - first) / (times[last] - times[first])
    }

    func nearestIndex(to position: Double) -> Int {
        let i = index(at: position)
        if i < start { return start }
        if i + 1 < times.count, time(i + 1) - position < position - time(i) { return i + 1 }
        return i
    }
}
