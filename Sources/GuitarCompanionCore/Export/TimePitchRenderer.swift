@preconcurrency import AVFoundation
import Accelerate
import Foundation

/// Offline speed / pitch processing with the same `AVAudioUnitTimePitch`
/// the player uses, so an export sounds like what was practised.
enum TimePitchRenderer {
    /// Processes `source` into `destination` and returns the output peak.
    static func process(_ source: URL, to destination: URL, rate: Float, pitchSemitones: Float,
                        settings: [String: Any]) throws -> Float {
        let input = try AVAudioFile(forReading: source)
        let format = input.processingFormat
        let engine = AVAudioEngine()
        let player = AVAudioPlayerNode()
        let timePitch = AVAudioUnitTimePitch()
        timePitch.rate = min(max(rate, MultitrackPlayerLimits.rate.lowerBound), MultitrackPlayerLimits.rate.upperBound)
        timePitch.pitch = min(max(pitchSemitones, MultitrackPlayerLimits.pitch.lowerBound), MultitrackPlayerLimits.pitch.upperBound) * 100
        engine.attach(player)
        engine.attach(timePitch)
        engine.connect(player, to: timePitch, format: format)
        engine.connect(timePitch, to: engine.mainMixerNode, format: format)
        try engine.enableManualRenderingMode(.offline, format: format, maximumFrameCount: 4096)
        try engine.start()
        player.scheduleFile(input, at: nil)
        player.play()
        defer { engine.stop() }

        let output = try AVAudioFile(forWriting: destination, settings: settings,
                                     commonFormat: .pcmFormatFloat32, interleaved: false)
        let expected = AVAudioFramePosition((Double(input.length) / Double(timePitch.rate)).rounded())
        // The unit delays its output; drop that much from the start and render it extra at the end.
        var skip = AVAudioFramePosition((timePitch.latency * format.sampleRate).rounded())
        let buffer = AVAudioPCMBuffer(pcmFormat: engine.manualRenderingFormat, frameCapacity: 4096)!
        var written: AVAudioFramePosition = 0
        var peak: Float = 0
        while written < expected {
            let status = try engine.renderOffline(4096, to: buffer)
            guard status == .success else { break }
            var offset = 0
            if skip > 0 {
                offset = Int(min(skip, AVAudioFramePosition(buffer.frameLength)))
                skip -= AVAudioFramePosition(offset)
            }
            let count = min(Int(buffer.frameLength) - offset, Int(expected - written))
            guard count > 0 else { continue }
            let chunk = AVAudioPCMBuffer(pcmFormat: buffer.format, frameCapacity: AVAudioFrameCount(count))!
            chunk.frameLength = AVAudioFrameCount(count)
            for ch in 0..<Int(buffer.format.channelCount) {
                chunk.floatChannelData![ch].update(from: buffer.floatChannelData![ch].advanced(by: offset), count: count)
                var p: Float = 0
                vDSP_maxmgv(chunk.floatChannelData![ch], 1, &p, vDSP_Length(count))
                peak = max(peak, p)
            }
            try output.write(from: chunk)
            written += AVAudioFramePosition(count)
        }
        return peak
    }
}

enum MultitrackPlayerLimits {
    static let rate: ClosedRange<Float> = 0.5...1.5
    static let pitch: ClosedRange<Float> = -12...12
}
