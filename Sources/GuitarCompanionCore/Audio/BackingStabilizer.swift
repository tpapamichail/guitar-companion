import Accelerate
import AVFoundation
import Foundation

/// Reversible compensation for backing that dips as the singer gets louder.
/// All instruments and both stereo channels share one gain curve. The analysis
/// uses the separated audio before any mute, solo, fader or vocal leveling.
public enum BackingStabilizer {
    private static let hopsPerSecond = 20

    /// A separation has its own immutable job directory. Publish all copies in
    /// one rename so a simultaneous export can never read a half-written lane.
    public static func processedStems(_ stems: [StemKind: URL]) throws -> [StemKind: URL] {
        guard let voice = stems[.vocals], stems.count > 1 else { return stems }
        let parent = voice.deletingLastPathComponent()
        let folder = parent.appendingPathComponent("stable-backing-v1", isDirectory: true)
        let band = stems.filter { $0.key != .vocals }
        let fm = FileManager.default
        var result = stems
        for kind in band.keys { result[kind] = folder.appendingPathComponent(kind.rawValue + ".wav") }
        func cached() -> Bool { band.keys.allSatisfy { fm.fileExists(atPath: result[$0]!.path) } }
        if cached() { return result }

        let vocals = try AVAudioFile(forReading: voice)
        let files = try band.mapValues { try AVAudioFile(forReading: $0) }
        let format = vocals.processingFormat
        guard files.values.allSatisfy({ $0.length == vocals.length && $0.processingFormat == format }) else {
            throw PlayerError.mismatchedStems("Backing and vocals must have the same audio format and length")
        }
        let hop = AVAudioFrameCount(max(1, format.sampleRate / Double(hopsPerSecond)))
        let gain = try analyze(vocals: vocals, band: Array(files.values), hop: hop)
        guard gain.contains(where: { $0 > 1 }) else { return stems }

        let temp = parent.appendingPathComponent(".backing-\(UUID().uuidString)", isDirectory: true)
        try fm.createDirectory(at: temp, withIntermediateDirectories: false)
        defer { try? fm.removeItem(at: temp) }
        for (kind, file) in files {
            try render(file, gain: gain, hop: hop, to: temp.appendingPathComponent(kind.rawValue + ".wav"))
        }
        do { try fm.moveItem(at: temp, to: folder) }
        catch { if !cached() { throw error } }
        return result
    }

    /// Stream one 50 ms block at a time, keeping only powers and peak values.
    private static func analyze(vocals: AVAudioFile, band: [AVAudioFile], hop: AVAudioFrameCount) throws -> [Float] {
        let format = vocals.processingFormat
        let channels = Int(format.channelCount)
        let buffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: hop)!
        let sum = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: hop)!
        var voice = [Double](), music = [Double](), peaks = [Float]()
        while vocals.framePosition < vocals.length {
            try Task.checkCancellation()
            try vocals.read(into: buffer, frameCount: hop)
            let n = vDSP_Length(buffer.frameLength)
            guard n > 0 else { throw PlayerError.mismatchedStems("Unexpected end of vocals") }
            var vocalPower: Float = 0, musicPower: Float = 0, peak: Float = 0
            for ch in 0..<channels {
                var power: Float = 0
                vDSP_measqv(buffer.floatChannelData![ch], 1, &power, n)
                vocalPower += power
                vDSP_vclr(sum.floatChannelData![ch], 1, n)
            }
            for file in band {
                try file.read(into: buffer, frameCount: hop)
                guard buffer.frameLength == n else { throw PlayerError.mismatchedStems("Short backing stem") }
                for ch in 0..<channels {
                    let samples = buffer.floatChannelData![ch], total = sum.floatChannelData![ch]
                    var p: Float = 0
                    vDSP_maxmgv(samples, 1, &p, n)
                    peak = max(peak, p)
                    vDSP_vadd(samples, 1, total, 1, total, 1, n)
                }
            }
            for ch in 0..<channels {
                var power: Float = 0, p: Float = 0
                vDSP_measqv(sum.floatChannelData![ch], 1, &power, n)
                vDSP_maxmgv(sum.floatChannelData![ch], 1, &p, n)
                musicPower += power
                peak = max(peak, p)
            }
            voice.append(Double(vocalPower) / Double(channels))
            music.append(Double(musicPower) / Double(channels))
            peaks.append(peak)
        }
        return gains(voice: voice, music: music, peaks: peaks)
    }

    private static func smooth(_ values: [Double]) -> [Double] {
        values.indices.map { i in
            let window = values[max(0, i - 5)...min(values.count - 1, i + 5)]
            return window.reduce(0, +) / Double(window.count)
        }
    }

    static func gains(voice: [Double], music: [Double], peaks: [Float]) -> [Float] {
        let count = music.count
        guard count > hopsPerSecond else { return [] }
        func db(_ power: Double) -> Double { 10 * log10(power + 1e-20) }
        let v = smooth(voice), b = smooth(music)
        let level = b.map(db)
        let combined = b.indices.map { db(b[$0] + v[$0]) }
        let share = b.indices.map { combined[$0] - level[$0] }

        // Fit the drop in backing level against the change in vocal share
        // over one second. A fixed backing with a vocal added has slope 0,
        // a mix held at constant power while the voice enters has slope 1.
        var cross = 0.0, energy = 0.0
        for i in hopsPerSecond..<count {
            let j = i - hopsPerSecond
            let drop = level[j] - level[i], change = share[i] - share[j]
            guard change > 0, db(v[i]) > db(v[j]) + 1, min(level[i], level[j]) > -40, abs(drop) < 8 else { continue }
            cross += drop * change
            energy += change * change
        }
        let confidence = min(1, max(0, (cross / max(energy, 1) - 0.4) / 0.3))
        guard confidence > 0 else { return [] }

        // Use nearby music with little singing as a reference. Ignore breaks,
        // fades, and changes of section where the whole mix changes level.
        let reference = b.indices.map { level[$0] > -45 && db(v[$0]) < level[$0] - 9 }
        var boost = [Double](repeating: 0, count: count)
        let radius = 110  // 5.5 seconds either side
        for i in b.indices where level[i] > -45 && db(v[i]) > -42 && share[i] > 0.35 {
            let range = max(0, i - radius)...min(count - 1, i + radius)
            let nearby = range.filter { reference[$0] }.map { level[$0] }.sorted()
            guard nearby.count >= 6 else { continue }
            let target = nearby[Int(Double(nearby.count) * 0.65)]
            let dip = target - level[i]
            let similar = min(1, max(0, (4 - abs(target - combined[i])) / 2))
            let presence = min(1, max(0, (10 - dip) / 3))
            boost[i] = max(0, min(4, dip, share[i] - 0.35)) * confidence * similar * presence
        }

        // Limit both endpoints of each ramp and ease into and out of peaks.
        var curve = smooth(boost)
        for i in curve.indices {
            let peak = max(peaks[i], peaks[max(0, i - 1)])
            if peak > 0 { curve[i] = min(curve[i], max(0, 20 * log10(0.99 / Double(peak)))) }
            if i > 0 { curve[i] = min(curve[i], curve[i - 1] + 0.5) }
        }
        for i in (0..<(count - 1)).reversed() { curve[i] = min(curve[i], curve[i + 1] + 0.5) }
        return curve.map { Float(pow(10, $0 / 20)) }
    }

    private static func render(_ input: AVAudioFile, gain: [Float], hop: AVAudioFrameCount, to url: URL) throws {
        input.framePosition = 0
        let format = input.processingFormat
        var settings = format.settings
        settings[AVLinearPCMIsNonInterleaved] = false
        let output = try AVAudioFile(forWriting: url, settings: settings,
                                     commonFormat: .pcmFormatFloat32, interleaved: false)
        let buffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: hop)!
        for i in gain.indices {
            try Task.checkCancellation()
            try input.read(into: buffer, frameCount: hop)
            var step = (gain[min(i + 1, gain.count - 1)] - gain[i]) / Float(hop)
            for ch in 0..<Int(format.channelCount) {
                var start = gain[i]
                let samples = buffer.floatChannelData![ch]
                vDSP_vrampmul(samples, 1, &start, &step, samples, 1, vDSP_Length(buffer.frameLength))
            }
            try output.write(from: buffer)
        }
    }
}
