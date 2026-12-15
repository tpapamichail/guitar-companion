@preconcurrency import AVFoundation
import Accelerate
import Foundation

/// Chooses which stems feed each analysis.
public enum AudioAnalyzer {
    /// Drums carry the clearest beat; otherwise everything but the vocals.
    public static func rhythmStems(_ stems: [StemKind]) -> [StemKind] {
        if stems.contains(.drums) { return [.drums] }
        let withoutVocals = stems.filter { $0 != .vocals }
        return withoutVocals.isEmpty ? stems : withoutVocals
    }

    /// Harmony without drums (noise) and vocals (melody, vibrato).
    public static func harmonyStems(_ stems: [StemKind]) -> [StemKind] {
        let harmonic = stems.filter { $0 != .drums && $0 != .vocals }
        return harmonic.isEmpty ? stems : harmonic
    }

    /// Runs tempo, key and chord detection on the song's stems.
    public static func analyze(stems: [StemKind: URL], stemsFolder: String) throws -> SongAnalysis {
        let kinds = Array(stems.keys)
        let (rhythm, sampleRate) = try mono(of: rhythmStems(kinds).compactMap { stems[$0] })
        let (harmony, _) = try mono(of: harmonyStems(kinds).compactMap { stems[$0] })
        let tempo = TempoEstimator.estimate(rhythm, sampleRate: sampleRate)
        let duration = Double(harmony.count) / sampleRate
        let chroma = Chromagram(harmony, sampleRate: sampleRate)
        let key = KeyEstimator.estimate(chroma: chroma)
        var grid: [Double]? = nil
        if tempo.confidence >= 0.3 {
            grid = tempo.beats ?? Array(stride(from: tempo.firstBeat, to: duration, by: 60 / tempo.bpm))
        }
        let chords = ChordEstimator.estimate(chroma: chroma, duration: duration, beatTimes: grid)
        var analysis = SongAnalysis(stemsFolder: stemsFolder, detectedBPM: tempo.bpm, bpmConfidence: tempo.confidence,
                                    detectedFirstBeat: tempo.firstBeat, detectedKey: key.confidence > 0 ? key.key : nil,
                                    keyConfidence: key.confidence, chords: chords)
        analysis.detectedBeats = tempo.beats
        return analysis
    }

    /// Sum of the files, folded to mono.
    static func mono(of urls: [URL]) throws -> ([Float], Double) {
        var result: [Float] = []
        var sampleRate = 44_100.0
        for url in urls {
            let file = try AVAudioFile(forReading: url)
            sampleRate = file.processingFormat.sampleRate
            if result.isEmpty { result = [Float](repeating: 0, count: Int(file.length)) }
            let chunk = AVAudioPCMBuffer(pcmFormat: file.processingFormat, frameCapacity: 65_536)!
            var position = 0
            while file.framePosition < file.length {
                try file.read(into: chunk)
                let n = min(Int(chunk.frameLength), result.count - position)
                guard n > 0 else { break }
                let channels = Int(chunk.format.channelCount)
                var scale = 1 / Float(channels)
                result.withUnsafeMutableBufferPointer { out in
                    for ch in 0..<channels {
                        vDSP_vsma(chunk.floatChannelData![ch], 1, &scale, out.baseAddress! + position, 1,
                                  out.baseAddress! + position, 1, vDSP_Length(n))
                    }
                }
                position += n
            }
        }
        return (result, sampleRate)
    }
}
