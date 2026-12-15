import Accelerate
@preconcurrency import AVFoundation
import Synchronization

/// One peak per tap buffer. The render callback never waits for the UI.
final class StemMeter: Sendable {
    private let peak = Atomic<UInt32>(0)

    func measure(_ buffer: AVAudioPCMBuffer) {
        var maximum: Float = 0
        if let channels = buffer.floatChannelData, buffer.frameLength > 0 {
            for i in 0..<Int(buffer.format.channelCount) {
                var value: Float = 0
                vDSP_maxmgv(channels[i], vDSP_Stride(buffer.stride), &value, vDSP_Length(buffer.frameLength))
                maximum = max(maximum, value)
            }
        }
        peak.store(maximum.bitPattern, ordering: .relaxed)
    }

    /// Map −60…0 dBFS onto the displayed range.
    func level(gain: Float) -> Float {
        let amplitude = Float(bitPattern: peak.load(ordering: .relaxed)) * gain
        guard amplitude > 0.001 else { return 0 }
        return min(1, max(0, 1 + log10(amplitude) / 3))
    }
}
