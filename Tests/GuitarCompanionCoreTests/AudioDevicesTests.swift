import Foundation
import Testing
@testable import GuitarCompanionCore

@Suite struct AudioDevicesTests {
    @Test func listsInputDevicesWithChannels() throws {
        let inputs = AudioDevices.inputs()
        // This machine always has at least one input (built-in microphone).
        #expect(!inputs.isEmpty)
        #expect(inputs.allSatisfy { $0.inputChannels > 0 && !$0.uid.isEmpty && !$0.name.isEmpty })
        #expect(Set(inputs.map(\.uid)).count == inputs.count)
        let first = try #require(inputs.first)
        #expect(AudioDevices.device(uid: first.uid)?.id == first.id)
        #expect(AudioDevices.device(uid: "no-such-device") == nil)
    }

    @Test func channelLabelsAreOneBased() {
        let device = AudioDevice(id: 1, uid: "x", name: "Interface", inputChannels: 2)
        #expect(device.channelLabels == ["Input 1", "Input 2"])
    }
}
