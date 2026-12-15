@preconcurrency import AVFoundation
import Foundation

public struct CountIn: Hashable, Sendable {
    public var beats: Int
    public var bpm: Double
    public var beatsPerBar: Int
    public private(set) var groups: Set<Int> = []
    private var beatMap: BeatMap?

    public init(beats: Int, bpm: Double, beatsPerBar: Int = 4) {
        self.beatsPerBar = max(1, beatsPerBar)
        self.beats = beats
        self.bpm = bpm
    }

    public init(bars: Int, analysis: SongAnalysis) {
        self.init(beats: bars * analysis.beatsPerBar, bpm: analysis.bpm * Double(analysis.clickDivision),
                  beatsPerBar: analysis.beatsPerBar)
        let starts = analysis.meter.groupStarts
        groups = Set((0..<beats).filter { starts.contains($0 % beatsPerBar) })
        beatMap = analysis.beatMap
    }

    func starting(at time: Double) -> CountIn {
        var count = self
        count.bpm = beatMap?.bpm(at: time) ?? bpm
        count.beatMap = nil
        return count
    }

    func frames(sampleRate: Double) -> AVAudioFramePosition {
        AVAudioFramePosition((Double(beats) * 60 / bpm * sampleRate).rounded())
    }
}

/// Metronome audio: short decaying sine clicks, higher on the first beat of a bar.
public enum ClickTrack {
    private static func click(frequency: Float, amplitude: Float, sampleRate: Double) -> [Float] {
        let count = Int(0.025 * sampleRate)
        return (0..<count).map { i in
            let t = Float(i) / Float(sampleRate)
            return amplitude * sin(2 * .pi * frequency * t) * exp(-t * 160)
        }
    }

    /// Stereo float buffer of `frames` with a click at each beat time.
    public static func buffer(beats: [Double], downbeats: Set<Int>, groups: Set<Int> = [],
                              frames: AVAudioFramePosition, sampleRate: Double) -> AVAudioPCMBuffer {
        let format = AVAudioFormat(standardFormatWithSampleRate: sampleRate, channels: 2)!
        let buffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: AVAudioFrameCount(max(frames, 1)))!
        buffer.frameLength = AVAudioFrameCount(frames)
        let normal = click(frequency: 1_000, amplitude: 0.45, sampleRate: sampleRate)
        let group = click(frequency: 1_300, amplitude: 0.52, sampleRate: sampleRate)
        let accent = click(frequency: 1_600, amplitude: 0.6, sampleRate: sampleRate)
        for ch in 0..<2 {
            let out = buffer.floatChannelData![ch]
            out.update(repeating: 0, count: Int(frames))
            for (index, time) in beats.enumerated() {
                let start = Int((time * sampleRate).rounded())
                let sound = downbeats.contains(index) ? accent : groups.contains(index) ? group : normal
                for (i, s) in sound.enumerated() where start + i >= 0 && start + i < Int(frames) { out[start + i] += s }
            }
        }
        return buffer
    }

    public static func write(to url: URL, beats: [Double], downbeats: Set<Int>, groups: Set<Int> = [],
                             frames: AVAudioFramePosition, sampleRate: Double) throws {
        let settings: [String: Any] = [AVFormatIDKey: kAudioFormatLinearPCM, AVSampleRateKey: sampleRate,
                                       AVNumberOfChannelsKey: 2, AVLinearPCMBitDepthKey: 32, AVLinearPCMIsFloatKey: true]
        let file = try AVAudioFile(forWriting: url, settings: settings, commonFormat: .pcmFormatFloat32, interleaved: false)
        // Write in chunks to bound memory for long songs.
        let chunk: AVAudioFramePosition = 1 << 20
        var start: AVAudioFramePosition = 0
        while start < frames {
            let count = min(chunk, frames - start)
            let offset = Double(start) / sampleRate
            let local = beats.enumerated().filter { $0.element >= offset - 0.05 && $0.element < offset + Double(count) / sampleRate }
            func indices(_ accents: Set<Int>) -> Set<Int> {
                Set(local.indices.filter { accents.contains(local[$0].offset) })
            }
            let part = buffer(beats: local.map { $0.element - offset },
                              downbeats: indices(downbeats), groups: indices(groups),
                              frames: count, sampleRate: sampleRate)
            try file.write(from: part)
            start += count
        }
    }
}
