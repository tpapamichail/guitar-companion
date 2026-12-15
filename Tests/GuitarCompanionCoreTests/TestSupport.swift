import AVFoundation
import Foundation
@testable import GuitarCompanionCore

/// Creates a unique temporary directory, removed by the caller's `defer`.
func makeTempDir() throws -> URL {
    let url = FileManager.default.temporaryDirectory
        .appendingPathComponent("gc-tests-\(UUID().uuidString)", isDirectory: true)
    try FileManager.default.createDirectory(at: url, withIntermediateDirectories: true)
    return url
}

func sampleSong(title: String = "Test Song", imported: Date = Date(timeIntervalSince1970: 1_000)) -> Song {
    Song(id: UUID(), title: title, artist: "Synthetic Band", album: "Fixtures",
         durationSeconds: 3, sampleRate: 44_100, sourceFileName: "source.wav",
         originalPath: "/Users/someone/Music/test.wav", dateImported: imported)
}

/// Writes a synthetic stereo sine-wave file (original fixture, no licensing concerns).
/// `generator` receives (frameIndex, sampleRate) and returns a sample in -1...1.
@discardableResult
func writeTone(to url: URL, seconds: Double = 1, sampleRate: Double = 44_100,
               settings: [String: Any]? = nil,
               generator: (Int, Double) -> Float = { i, sr in 0.5 * sin(2 * .pi * 440 * Float(i) / Float(sr)) }) throws -> AVAudioFramePosition {
    let format = AVAudioFormat(standardFormatWithSampleRate: sampleRate, channels: 2)!
    let frames = AVAudioFrameCount(seconds * sampleRate)
    let buffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: frames)!
    buffer.frameLength = frames
    for i in 0..<Int(frames) {
        let s = generator(i, sampleRate)
        buffer.floatChannelData![0][i] = s
        buffer.floatChannelData![1][i] = s
    }
    let fileSettings = settings ?? [
        AVFormatIDKey: kAudioFormatLinearPCM, AVSampleRateKey: sampleRate,
        AVNumberOfChannelsKey: 2, AVLinearPCMBitDepthKey: 32, AVLinearPCMIsFloatKey: true,
    ]
    let file = try AVAudioFile(forWriting: url, settings: fileSettings,
                               commonFormat: .pcmFormatFloat32, interleaved: false)
    try file.write(from: buffer)
    return AVAudioFramePosition(frames)
}
