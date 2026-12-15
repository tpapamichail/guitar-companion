@preconcurrency import AVFoundation
import Foundation

public enum TakeError: Error, LocalizedError, Equatable {
    case empty
    case outsideSong
    case conversionFailed

    public var errorDescription: String? {
        switch self {
        case .empty: "Nothing was recorded."
        case .outsideSong: "The recording does not overlap the song."
        case .conversionFailed: "The recording could not be converted."
        }
    }
}

/// A finished capture before alignment.
public struct RawTake: Sendable {
    public var url: URL
    /// Host time of the first captured sample (before latency compensation).
    public var firstHostTime: UInt64
    public var frames: AVAudioFramePosition
    public var sampleRate: Double
}

/// Writes the rig's processed output to a mono file. `append` is called on an
/// audio thread; everything else on the caller's.
public final class TakeRecorder: @unchecked Sendable {
    private let lock = NSLock()
    private let url: URL
    private let sampleRate: Double
    private var file: AVAudioFile?
    private var firstHostTime: UInt64?
    private var frames: AVAudioFramePosition = 0
    private let mono: AVAudioFormat

    public init(url: URL, sampleRate: Double) throws {
        self.url = url
        self.sampleRate = sampleRate
        mono = AVAudioFormat(standardFormatWithSampleRate: sampleRate, channels: 1)!
        file = try AVAudioFile(forWriting: url, settings: mono.settings, commonFormat: .pcmFormatFloat32, interleaved: false)
    }

    public func append(_ buffer: AVAudioPCMBuffer, at time: AVAudioTime) {
        lock.lock(); defer { lock.unlock() }
        guard let file, let data = buffer.floatChannelData, buffer.frameLength > 0,
              let out = AVAudioPCMBuffer(pcmFormat: mono, frameCapacity: buffer.frameLength) else { return }
        if firstHostTime == nil, time.isHostTimeValid { firstHostTime = time.hostTime }
        let channels = Int(buffer.format.channelCount), count = Int(buffer.frameLength)
        out.frameLength = buffer.frameLength
        let dst = out.floatChannelData![0]
        for i in 0..<count {
            var sum: Float = 0
            for ch in 0..<channels { sum += data[ch][i] }
            dst[i] = sum / Float(channels)
        }
        do {
            try file.write(from: out)
            frames += AVAudioFramePosition(count)
        } catch {
            self.file = nil  // stop on a write error; finish() reports what was kept
        }
    }

    /// Closes the file.
    public func finish() throws -> RawTake {
        lock.lock(); defer { lock.unlock() }
        file = nil
        guard frames > 0, let firstHostTime else { throw TakeError.empty }
        return RawTake(url: url, firstHostTime: firstHostTime, frames: frames, sampleRate: sampleRate)
    }
}

/// Converts a raw capture into a song-length file aligned to the stems.
public enum TakeRenderer {
    /// - Parameters:
    ///   - songStart: song time (s) of the first raw sample; may be negative (count-in).
    ///   - rate: practice speed while recording; the take is stretched by 1/rate into song time.
    ///   - pitchSemitones: practice transposition; undone so the take matches the stems.
    /// - Returns: the song time range (s) the take covers.
    @discardableResult
    public static func render(raw: URL, songStart: Double, rate: Float, pitchSemitones: Float,
                              songFrames: AVAudioFramePosition, songSampleRate: Double,
                              to destination: URL) throws -> Range<Double> {
        let workDir = FileManager.default.temporaryDirectory.appendingPathComponent("take-\(UUID().uuidString)")
        try FileManager.default.createDirectory(at: workDir, withIntermediateDirectories: true)
        defer { try? FileManager.default.removeItem(at: workDir) }

        var source = raw
        if rate != 1 || pitchSemitones != 0 {
            let input = try AVAudioFile(forReading: raw)
            let stretched = workDir.appendingPathComponent("stretched.caf")
            _ = try TimePitchRenderer.process(raw, to: stretched, rate: 1 / rate, pitchSemitones: -pitchSemitones,
                                              settings: input.processingFormat.settings)
            source = stretched
        }
        var audio = try readMono(source)
        if audio.format.sampleRate != songSampleRate { audio = try resample(audio, to: songSampleRate) }

        let offset = AVAudioFramePosition((songStart * songSampleRate).rounded())
        let skip = max(0, -offset)
        let begin = max(0, offset)
        let end = min(songFrames, offset + AVAudioFramePosition(audio.frameLength))
        guard end > begin, skip < AVAudioFramePosition(audio.frameLength) else { throw TakeError.outsideSong }

        let format = AVAudioFormat(standardFormatWithSampleRate: songSampleRate, channels: 1)!
        let settings: [String: Any] = [
            AVFormatIDKey: kAudioFormatLinearPCM, AVSampleRateKey: songSampleRate, AVNumberOfChannelsKey: 1,
            AVLinearPCMBitDepthKey: 24, AVLinearPCMIsFloatKey: false, AVLinearPCMIsBigEndianKey: false,
        ]
        let partial = destination.deletingLastPathComponent()
            .appendingPathComponent(".\(destination.lastPathComponent).partial")
        try? FileManager.default.removeItem(at: partial)
        do {
            let out = try AVAudioFile(forWriting: partial, settings: settings, commonFormat: .pcmFormatFloat32,
                                      interleaved: false)
            try writeSilence(out, frames: begin, format: format)
            let body = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: AVAudioFrameCount(end - begin))!
            body.frameLength = AVAudioFrameCount(end - begin)
            body.floatChannelData![0].update(from: audio.floatChannelData![0].advanced(by: Int(skip)),
                                             count: Int(end - begin))
            try out.write(from: body)
            try writeSilence(out, frames: songFrames - end, format: format)
        }
        try? FileManager.default.removeItem(at: destination)
        try FileManager.default.moveItem(at: partial, to: destination)
        return (Double(begin) / songSampleRate)..<(Double(end) / songSampleRate)
    }

    private static func readMono(_ url: URL) throws -> AVAudioPCMBuffer {
        let file = try AVAudioFile(forReading: url)
        guard file.length > 0,
              let all = AVAudioPCMBuffer(pcmFormat: file.processingFormat, frameCapacity: AVAudioFrameCount(file.length))
        else { throw TakeError.empty }
        try file.read(into: all)
        let mono = AVAudioFormat(standardFormatWithSampleRate: file.processingFormat.sampleRate, channels: 1)!
        let out = AVAudioPCMBuffer(pcmFormat: mono, frameCapacity: all.frameLength)!
        out.frameLength = all.frameLength
        let channels = Int(all.format.channelCount)
        for i in 0..<Int(all.frameLength) {
            var sum: Float = 0
            for ch in 0..<channels { sum += all.floatChannelData![ch][i] }
            out.floatChannelData![0][i] = sum / Float(channels)
        }
        return out
    }

    private static func resample(_ buffer: AVAudioPCMBuffer, to sampleRate: Double) throws -> AVAudioPCMBuffer {
        let target = AVAudioFormat(standardFormatWithSampleRate: sampleRate, channels: 1)!
        guard let converter = AVAudioConverter(from: buffer.format, to: target) else { throw TakeError.conversionFailed }
        converter.sampleRateConverterQuality = AVAudioQuality.max.rawValue
        let capacity = AVAudioFrameCount(Double(buffer.frameLength) * sampleRate / buffer.format.sampleRate) + 1024
        let out = AVAudioPCMBuffer(pcmFormat: target, frameCapacity: capacity)!
        nonisolated(unsafe) var supplied = false
        var error: NSError?
        let status = converter.convert(to: out, error: &error) { _, inputStatus in
            if supplied { inputStatus.pointee = .endOfStream; return nil }
            supplied = true
            inputStatus.pointee = .haveData
            return buffer
        }
        guard status != .error, error == nil else { throw TakeError.conversionFailed }
        return out
    }

    private static func writeSilence(_ file: AVAudioFile, frames: AVAudioFramePosition, format: AVAudioFormat) throws {
        var remaining = frames
        let chunk = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: 65_536)!
        memset(chunk.floatChannelData![0], 0, 65_536 * MemoryLayout<Float>.size)
        while remaining > 0 {
            chunk.frameLength = AVAudioFrameCount(min(remaining, 65_536))
            try file.write(from: chunk)
            remaining -= AVAudioFramePosition(chunk.frameLength)
        }
    }
}
