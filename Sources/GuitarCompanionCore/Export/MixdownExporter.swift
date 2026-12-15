import Accelerate
@preconcurrency import AVFoundation
import Foundation

public enum ExportFormat: String, CaseIterable, Sendable {
    case wav, flac
    public var fileExtension: String { rawValue }
}

public enum ExportError: Error, Equatable, LocalizedError {
    case nothingToExport
    case mismatchedStems

    public var errorDescription: String? {
        switch self {
        case .nothingToExport: "Every stem is silent in the current mix, so there is nothing to export."
        case .mismatchedStems: "The stems do not share the same length and sample rate."
        }
    }
}

public struct ExportReport: Equatable, Sendable {
    /// Peak of the mix before protection, linear (1.0 = 0 dBFS).
    public var sourcePeak: Float
    /// Gain applied to keep the file below full scale (1 = untouched).
    public var normalizationGain: Float
}

/// Offline mixdown of stems with the mixer's gains and pans, written as
/// 24-bit WAV or FLAC. Two passes: measure the peak, then write with a single
/// static gain if the mix would clip — never a limiter, so the export is
/// transparent whenever it fits.
public enum MixdownExporter {
    static let ceiling: Float = 0.98   // ≈ −0.18 dBFS
    static let chunkFrames: AVAudioFrameCount = 32_768

    @discardableResult
    public static func export(stems: [StemKind: URL], mixer: MixerState, to url: URL,
                              format: ExportFormat) throws -> ExportReport {
        let active = stems.filter { mixer.effectiveGain(for: $0.key) > 0 }
        guard !active.isEmpty, mixer.masterVolume > 0 else { throw ExportError.nothingToExport }

        let files = try active.mapValues { try AVAudioFile(forReading: $0) }
        let first = files.values.first!
        let sampleRate = first.processingFormat.sampleRate
        guard files.values.allSatisfy({ $0.length == first.length && $0.processingFormat.sampleRate == sampleRate })
        else { throw ExportError.mismatchedStems }

        let peak = try render(files: files, mixer: mixer, sampleRate: sampleRate, gain: 1) { _ in }
        let gain: Float = peak > ceiling ? ceiling / peak : 1

        let output = try AVAudioFile(forWriting: url, settings: settings(format, sampleRate: sampleRate),
                                     commonFormat: .pcmFormatFloat32, interleaved: false)
        _ = try render(files: files, mixer: mixer, sampleRate: sampleRate, gain: gain) { try output.write(from: $0) }
        return ExportReport(sourcePeak: peak, normalizationGain: gain)
    }

    static func settings(_ format: ExportFormat, sampleRate: Double) -> [String: Any] {
        switch format {
        case .wav:
            [AVFormatIDKey: kAudioFormatLinearPCM, AVSampleRateKey: sampleRate, AVNumberOfChannelsKey: 2,
             AVLinearPCMBitDepthKey: 24, AVLinearPCMIsFloatKey: false, AVLinearPCMIsBigEndianKey: false]
        case .flac:
            [AVFormatIDKey: kAudioFormatFLAC, AVSampleRateKey: sampleRate, AVNumberOfChannelsKey: 2,
             AVEncoderBitDepthHintKey: 24]
        }
    }

    /// Mixes every chunk, hands it to `sink`, and returns the peak of the delivered audio.
    private static func render(files: [StemKind: AVAudioFile], mixer: MixerState, sampleRate: Double,
                               gain: Float, sink: (AVAudioPCMBuffer) throws -> Void) throws -> Float {
        let stereo = AVAudioFormat(standardFormatWithSampleRate: sampleRate, channels: 2)!
        let mix = AVAudioPCMBuffer(pcmFormat: stereo, frameCapacity: chunkFrames)!
        var peak: Float = 0
        var buffers: [StemKind: AVAudioPCMBuffer] = [:]
        for (kind, file) in files {
            file.framePosition = 0
            buffers[kind] = AVAudioPCMBuffer(pcmFormat: file.processingFormat, frameCapacity: chunkFrames)!
        }
        let length = files.values.first!.length
        var position: AVAudioFramePosition = 0

        while position < length {
            let frames = AVAudioFrameCount(min(AVAudioFramePosition(chunkFrames), length - position))
            mix.frameLength = frames
            for ch in 0..<2 { vDSP_vclr(mix.floatChannelData![ch], 1, vDSP_Length(frames)) }

            for (kind, file) in files {
                let buffer = buffers[kind]!
                try file.read(into: buffer, frameCount: frames)
                let level = mixer.effectiveGain(for: kind) * mixer.masterVolume * gain
                let pan = max(-1, min(1, mixer[kind].pan))
                // Balance law matching AVAudioMixing.pan for stereo sources.
                let channelGains = [level * min(1, 1 - pan), level * min(1, 1 + pan)]
                let sourceChannels = Int(buffer.format.channelCount)
                for ch in 0..<2 {
                    var g = channelGains[ch]
                    let src = buffer.floatChannelData![min(ch, sourceChannels - 1)]
                    vDSP_vsma(src, 1, &g, mix.floatChannelData![ch], 1, mix.floatChannelData![ch], 1,
                              vDSP_Length(buffer.frameLength))
                }
            }
            for ch in 0..<2 {
                var chunkPeak: Float = 0
                vDSP_maxmgv(mix.floatChannelData![ch], 1, &chunkPeak, vDSP_Length(frames))
                peak = max(peak, chunkPeak)
            }
            try sink(mix)
            position += AVAudioFramePosition(frames)
        }
        return peak
    }
}
