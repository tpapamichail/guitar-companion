import Foundation
import Testing
@testable import GuitarCompanionCore

@Suite struct AudioSnifferTests {
    @Test(arguments: [("tagged.m4a", AudioContainer.mpeg4), ("plain.mp3", .mp3), ("plain.flac", .flac)])
    func recognisesFixtureContainers(name: String, expected: AudioContainer) throws {
        #expect(AudioSniffer.container(of: try Data(contentsOf: fixture(name))) == expected)
    }

    @Test func recognisesWavAiffAndRawStreams() {
        #expect(AudioSniffer.container(of: Data("RIFF\0\0\0\0WAVEfmt ".utf8)) == .wav)
        #expect(AudioSniffer.container(of: Data("FORM\0\0\0\0AIFFCOMM".utf8)) == .aiff)
        #expect(AudioSniffer.container(of: Data("FORM\0\0\0\0AIFCCOMM".utf8)) == .aiff)
        #expect(AudioSniffer.container(of: Data([0xFF, 0xFB, 0x90, 0x44])) == .mp3)   // MPEG-1 Layer III frame
        #expect(AudioSniffer.container(of: Data([0xFF, 0xF1, 0x50, 0x80])) == .adts)  // AAC ADTS
    }

    @Test func rejectsRandomBytes() throws {
        #expect(AudioSniffer.container(of: try Data(contentsOf: fixture("corrupt.mp3"))) == nil)
        #expect(AudioSniffer.container(of: Data()) == nil)
        #expect(AudioSniffer.container(of: Data("hello world".utf8)) == nil)
    }
}
