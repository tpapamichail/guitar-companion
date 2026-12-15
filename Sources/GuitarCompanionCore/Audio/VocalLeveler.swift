import AVFoundation
import Foundation

/// Evens out loud and quiet vocal phrases by rendering a leveled copy of a
/// vocals stem (the stem itself is never changed).
///
/// Offline, so it can look ahead: the gain follows a phrase-length loudness
/// estimate centred on each moment and never "pumps" after a loud note.
/// Passages below the gate (pauses, breaths, bleed) are left at unity gain,
/// so background noise is not brought up.
public enum VocalLeveler {
    static let hop = 0.02                 // s between gain points
    static let loudnessWindow = 0.4       // s of audio behind each loudness estimate
    static let gainSmoothing = 0.2        // s moving average of the gain curve
    static let gateDB = -50.0             // below this a passage is left alone
    static let maxBoostDB = 20.0
    static let maxCutDB = 10.0
    static let ceiling: Float = 0.98      // peak limit of the result

    public static func render(_ input: URL, to output: URL) throws {
        let file = try AVAudioFile(forReading: input)
        let format = file.processingFormat
        let frames = Int(file.length)
        guard let buffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: AVAudioFrameCount(max(frames, 1))) else {
            throw PlayerError.mismatchedStems("cannot read \(input.lastPathComponent)")
        }
        try file.read(into: buffer)
        let channels = Int(format.channelCount)
        let data = (0..<channels).map { buffer.floatChannelData![$0] }

        let hopFrames = max(1, Int(hop * format.sampleRate))
        let hops = (frames + hopFrames - 1) / hopFrames
        var power = [Double](repeating: 0, count: hops), peak = [Float](repeating: 0, count: hops)
        for h in 0..<hops {
            let from = h * hopFrames, to = min(frames, from + hopFrames)
            var sum = 0.0
            var p: Float = 0
            for c in 0..<channels {
                for i in from..<to { sum += Double(data[c][i] * data[c][i]); p = max(p, abs(data[c][i])) }
            }
            power[h] = sum / Double(max(1, (to - from) * channels))
            peak[h] = p
        }

        // Phrase loudness: mean power over a centred window, active hops only.
        let half = max(1, Int(loudnessWindow / hop / 2))
        let db = power.map { 10 * log10($0 + 1e-20) }
        let active = db.map { $0 > gateDB }
        var loudness = [Double](repeating: -200, count: hops)
        for h in 0..<hops where active[h] {
            var sum = 0.0, n = 0
            for k in max(0, h - half)...min(hops - 1, h + half) where active[k] { sum += power[k]; n += 1 }
            loudness[h] = 10 * log10(sum / Double(n) + 1e-20)
        }
        // Target: the stem's loud phrases (90th percentile), so leveling lifts quiet ones.
        let activeLoudness = loudness.enumerated().filter { active[$0.offset] }.map(\.element).sorted()
        guard !activeLoudness.isEmpty else { try write(buffer, like: format, to: output); return }
        let target = activeLoudness[min(activeLoudness.count - 1, Int(Double(activeLoudness.count) * 0.9))]

        var gainDB = (0..<hops).map { h in
            active[h] ? min(max(target - loudness[h], -maxCutDB), maxBoostDB) : 0
        }
        let smooth = max(1, Int(gainSmoothing / hop / 2))
        gainDB = (0..<hops).map { h in
            let range = max(0, h - smooth)...min(hops - 1, h + smooth)
            return range.reduce(0) { $0 + gainDB[$1] } / Double(range.count)
        }
        // Never push a peak past the ceiling (checked against neighbours too,
        // because the gain is interpolated between hop centres).
        var gain = gainDB.map { Float(pow(10, $0 / 20)) }
        for h in 0..<hops {
            let p = peak[max(0, h - 1)...min(hops - 1, h + 1)].max() ?? 0
            if p > 0 { gain[h] = min(gain[h], ceiling / p) }
        }

        for i in 0..<frames {
            let position = Double(i) / Double(hopFrames) - 0.5
            let h0 = max(0, min(hops - 1, Int(position.rounded(.down))))
            let h1 = min(hops - 1, h0 + 1)
            let t = Float(min(max(position - Double(h0), 0), 1))
            let g = gain[h0] + (gain[h1] - gain[h0]) * t
            for c in 0..<channels { data[c][i] = min(max(data[c][i] * g, -ceiling), ceiling) }
        }
        try write(buffer, like: format, to: output)
    }

    private static func write(_ buffer: AVAudioPCMBuffer, like format: AVAudioFormat, to url: URL) throws {
        let settings: [String: Any] = [
            AVFormatIDKey: kAudioFormatLinearPCM, AVSampleRateKey: format.sampleRate,
            AVNumberOfChannelsKey: format.channelCount, AVLinearPCMBitDepthKey: 32, AVLinearPCMIsFloatKey: true,
        ]
        let file = try AVAudioFile(forWriting: url, settings: settings, commonFormat: .pcmFormatFloat32, interleaved: false)
        try file.write(from: buffer)
    }
}
