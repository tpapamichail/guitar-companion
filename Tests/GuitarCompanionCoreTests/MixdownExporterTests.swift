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

private func peak(_ b: AVAudioPCMBuffer) -> Float {
    var p: Float = 0
    for ch in 0..<Int(b.format.channelCount) { for i in 0..<Int(b.frameLength) { p = max(p, abs(b.floatChannelData![ch][i])) } }
    return p
}

@Suite struct MixdownExporterTests {
    func stems(_ dir: URL, vocalsAmp: Float = 0.3, instAmp: Float = 0.2) throws -> [StemKind: URL] {
        let v = dir.appendingPathComponent("vocals.wav"), i = dir.appendingPathComponent("instrumental.wav")
        try writeTone(to: v, seconds: 1.2) { n, sr in vocalsAmp * sin(2 * .pi * 440 * Float(n) / Float(sr)) }
        try writeTone(to: i, seconds: 1.2) { n, sr in instAmp * sin(2 * .pi * 110 * Float(n) / Float(sr)) }
        return [.vocals: v, .instrumental: i]
    }

    @Test func vocalsOnlyExportMatchesTheVocalStem() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let s = try stems(dir)
        var mixer = MixerState(stems: [.vocals, .instrumental])
        mixer[.instrumental].isMuted = true
        let out = dir.appendingPathComponent("export.wav")
        let report = try MixdownExporter.export(stems: s, mixer: mixer, to: out, format: .wav)
        let exported = try readAll(out), vocals = try readAll(s[.vocals]!)
        #expect(exported.frameLength == vocals.frameLength)
        var maxDiff: Float = 0
        for i in 0..<Int(vocals.frameLength) {
            maxDiff = max(maxDiff, abs(exported.floatChannelData![0][i] - vocals.floatChannelData![0][i]))
        }
        #expect(maxDiff < 1e-4)  // 24-bit quantisation
        #expect(report.normalizationGain == 1)
    }

    @Test func mixSumsStemsWithGains() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let s = try stems(dir)
        var mixer = MixerState(stems: [.vocals, .instrumental])
        mixer[.vocals].volume = 0.5
        let out = dir.appendingPathComponent("mix.wav")
        try MixdownExporter.export(stems: s, mixer: mixer, to: out, format: .wav)
        let mix = try readAll(out), v = try readAll(s[.vocals]!), inst = try readAll(s[.instrumental]!)
        let i = 1234
        let expected = 0.5 * v.floatChannelData![0][i] + inst.floatChannelData![0][i]
        #expect(abs(mix.floatChannelData![0][i] - expected) < 1e-4)
    }

    @Test func loudMixIsScaledToAvoidClipping() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let s = try stems(dir, vocalsAmp: 0.9, instAmp: 0.9)
        let out = dir.appendingPathComponent("loud.wav")
        let report = try MixdownExporter.export(stems: s, mixer: MixerState(stems: [.vocals, .instrumental]), to: out, format: .wav)
        #expect(report.sourcePeak > 1)
        #expect(report.normalizationGain < 1)
        #expect(peak(try readAll(out)) <= 0.99)
    }

    @Test func exportsFLAC() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        let s = try stems(dir)
        let out = dir.appendingPathComponent("mix.flac")
        try MixdownExporter.export(stems: s, mixer: MixerState(stems: [.vocals, .instrumental]), to: out, format: .flac)
        let file = try AVAudioFile(forReading: out)
        #expect(file.fileFormat.settings[AVFormatIDKey] as? UInt32 == kAudioFormatFLAC)
        #expect(file.length == AVAudioFramePosition(1.2 * 44_100))
    }

    @Test func silentMixIsRefused() throws {
        let dir = try makeTempDir(); defer { try? FileManager.default.removeItem(at: dir) }
        var mixer = MixerState(stems: [.vocals, .instrumental])
        mixer[.vocals].isMuted = true; mixer[.instrumental].isMuted = true
        #expect(throws: ExportError.nothingToExport) {
            try MixdownExporter.export(stems: try stems(dir), mixer: mixer, to: dir.appendingPathComponent("x.wav"), format: .wav)
        }
    }
}
