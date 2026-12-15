import Foundation

public enum AudioContainer: String, Sendable {
    case wav, aiff, flac, mp3, mpeg4, adts
}

/// Identifies an audio container from its leading bytes. CoreAudio is
/// permissive and will "decode" random data as MPEG audio when it finds a
/// stray frame sync, so the importer requires a recognised signature first.
public enum AudioSniffer {
    public static func container(of header: Data) -> AudioContainer? {
        let b = [UInt8](header.prefix(12))
        func ascii(_ range: Range<Int>, _ text: String) -> Bool {
            b.count >= range.upperBound && Array(b[range]) == Array(text.utf8)
        }
        if ascii(0..<4, "RIFF"), ascii(8..<12, "WAVE") { return .wav }
        if ascii(0..<4, "FORM"), ascii(8..<12, "AIFF") || ascii(8..<12, "AIFC") { return .aiff }
        if ascii(0..<4, "fLaC") { return .flac }
        if ascii(4..<8, "ftyp") { return .mpeg4 }
        if ascii(0..<3, "ID3") { return .mp3 }
        guard b.count >= 2, b[0] == 0xFF, b[1] & 0xE0 == 0xE0 else { return nil }
        let layer = (b[1] >> 1) & 0x03
        if layer == 0 { return b[1] & 0xF6 == 0xF0 ? .adts : nil }
        return .mp3
    }

    public static func container(ofFileAt url: URL) -> AudioContainer? {
        guard let handle = try? FileHandle(forReadingFrom: url) else { return nil }
        defer { try? handle.close() }
        return container(of: (try? handle.read(upToCount: 12)) ?? Data())
    }
}
