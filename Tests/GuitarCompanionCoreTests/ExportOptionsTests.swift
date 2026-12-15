import AVFoundation
import Foundation
import Testing
@testable import GuitarCompanionCore

private func readAll(_ url: URL) throws -> AVAudioPCMBuffer {
    let file = try AVAudioFile(forReading: url)
    let buffer = AVAudioPCMBuffer(pcmFormat: file.processingFormat, frameCapacity: AVAudioFrameCount(file.length))!
    try file.read(into: buffer)
    return buffer
}

private func zeroCrossingFrequency(_ b: AVAudioPCMBuffer, from: Int, to: Int) -> Double {
    let x = b.floatChannelData![0]
    var crossings = 0
    for i in (from + 1)..<to where x[i - 1] < 0 && x[i] >= 0 { crossings += 1 }
    return Double(crossings) / (Double(to - from) / b.format.sampleRate)
}

@Suite struct ExportOptionsTests {
    func tone(_ dir: URL, seconds: Double = 2) throws -> [StemKind: URL] {
        let url = dir.appendingPathComponent("guitar.wav")
        try writeTone(to: url, seconds: seconds) { n, sr in 0.4 * sin(2 * .pi * 440 * Float(n) / Float(sr)) }
        return [.guitar: url]
    }

    @Test func slowedExportIsLongerButKeepsThePitch() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let out = dir.appendingPathComponent("slow.wav")
        try MixdownExporter.export(stems: try tone(dir), mixer: MixerState(stems: [.guitar]), to: out,
                                   format: .wav, rate: 0.5)
        let b = try readAll(out)
        #expect(abs(Double(b.frameLength) / b.format.sampleRate - 4.0) < 0.05)
        #expect(abs(zeroCrossingFrequency(b, from: 22_050, to: Int(b.frameLength) - 22_050) - 440) < 5)
    }

    @Test func transposedExportShiftsThePitch() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let out = dir.appendingPathComponent("up.wav")
        try MixdownExporter.export(stems: try tone(dir), mixer: MixerState(stems: [.guitar]), to: out,
                                   format: .wav, pitchSemitones: 12)
        let b = try readAll(out)
        #expect(abs(Double(b.frameLength) / b.format.sampleRate - 2.0) < 0.05)
        #expect(abs(zeroCrossingFrequency(b, from: 22_050, to: Int(b.frameLength) - 22_050) - 880) < 10)
    }

    @Test func mp3ExportUsesTheExternalEncoder() throws {
        guard let ffmpeg = ToolLocator.ffmpeg() else { return }   // optional dependency
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let out = dir.appendingPathComponent("mix.mp3")
        try MixdownExporter.export(stems: try tone(dir), mixer: MixerState(stems: [.guitar]), to: out,
                                   format: .mp3, encoder: ffmpeg)
        #expect(AudioSniffer.container(ofFileAt: out) == .mp3)
        let b = try readAll(out)
        #expect(abs(Double(b.frameLength) / b.format.sampleRate - 2.0) < 0.1)
        // No temporary files are left next to the export.
        #expect(try FileManager.default.contentsOfDirectory(atPath: dir.path).sorted() == ["guitar.wav", "mix.mp3"])
    }

    @Test func mp3ExportWithoutEncoderFails() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        #expect(throws: ExportError.encoderMissing) {
            try MixdownExporter.export(stems: try tone(dir), mixer: MixerState(stems: [.guitar]),
                                       to: dir.appendingPathComponent("x.mp3"), format: .mp3, encoder: nil)
        }
    }

    @Test func toolLocatorSearchesOnlyTheGivenDirectories() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        #expect(ToolLocator.ffmpeg(searching: [dir]) == nil)
        let tool = dir.appendingPathComponent("ffmpeg")
        FileManager.default.createFile(atPath: tool.path, contents: Data("#!/bin/sh\n".utf8),
                                       attributes: [.posixPermissions: 0o755])
        #expect(ToolLocator.ffmpeg(searching: [dir]) == tool)
    }
}
