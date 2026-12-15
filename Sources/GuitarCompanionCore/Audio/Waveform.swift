import Accelerate
@preconcurrency import AVFoundation
import Foundation

/// Peak envelope for waveform display: the maximum absolute sample of the
/// summed input files in each of `bins` equal time slices (clamped to 1).
public enum Waveform {
    static let chunkFrames: AVAudioFrameCount = 65_536

    public static func peaks(of url: URL, bins: Int) throws -> [Float] {
        try peaks(of: [url], bins: bins)
    }

    public static func peaks(of urls: [URL], bins: Int) throws -> [Float] {
        guard bins > 0, !urls.isEmpty else { return [] }
        let files = try urls.map { try AVAudioFile(forReading: $0) }
        let length = files.map(\.length).min() ?? 0
        guard length > 0 else { return Array(repeating: 0, count: bins) }

        var peaks = [Float](repeating: 0, count: bins)
        let format = files[0].processingFormat
        let sum = AVAudioPCMBuffer(pcmFormat: AVAudioFormat(standardFormatWithSampleRate: format.sampleRate, channels: 1)!,
                                   frameCapacity: chunkFrames)!
        let buffers = files.map { AVAudioPCMBuffer(pcmFormat: $0.processingFormat, frameCapacity: chunkFrames)! }
        var position: AVAudioFramePosition = 0

        while position < length {
            let frames = AVAudioFrameCount(min(AVAudioFramePosition(chunkFrames), length - position))
            let out = sum.floatChannelData![0]
            vDSP_vclr(out, 1, vDSP_Length(frames))
            for (file, buffer) in zip(files, buffers) {
                try file.read(into: buffer, frameCount: frames)
                // mono fold-down: average of channels, then add to the sum
                let channels = Int(buffer.format.channelCount)
                var scale = 1 / Float(channels)
                for ch in 0..<channels {
                    vDSP_vsma(buffer.floatChannelData![ch], 1, &scale, out, 1, out, 1, vDSP_Length(frames))
                }
            }
            // Distribute this chunk's samples over the bins they belong to.
            var offset = 0
            while offset < Int(frames) {
                let absolute = position + AVAudioFramePosition(offset)
                let bin = min(Int(absolute * AVAudioFramePosition(bins) / length), bins - 1)
                let binEnd = AVAudioFramePosition(bin + 1) * length / AVAudioFramePosition(bins)
                let count = min(Int(binEnd - absolute), Int(frames) - offset)
                var peak: Float = 0
                vDSP_maxmgv(out + offset, 1, &peak, vDSP_Length(count))
                peaks[bin] = max(peaks[bin], min(peak, 1))
                offset += max(count, 1)
            }
            position += AVAudioFramePosition(frames)
        }
        return peaks
    }
}
