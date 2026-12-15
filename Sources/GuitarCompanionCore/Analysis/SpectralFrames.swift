import Accelerate
import Foundation

/// Hann-windowed magnitude spectra of successive frames (vDSP real FFT).
final class SpectralFrames {
    let frameSize: Int
    let hop: Int
    let sampleRate: Double
    private let log2n: vDSP_Length
    private let setup: FFTSetup
    private let window: [Float]

    init(frameSize: Int, hop: Int, sampleRate: Double) {
        precondition(frameSize > 0 && frameSize & (frameSize - 1) == 0, "frame size must be a power of two")
        self.frameSize = frameSize
        self.hop = hop
        self.sampleRate = sampleRate
        log2n = vDSP_Length(log2(Double(frameSize)))
        setup = vDSP_create_fftsetup(log2n, FFTRadix(kFFTRadix2))!
        window = vDSP.window(ofType: Float.self, usingSequence: .hanningDenormalized, count: frameSize, isHalfWindow: false)
    }

    deinit { vDSP_destroy_fftsetup(setup) }

    var binCount: Int { frameSize / 2 }
    func frequency(ofBin bin: Int) -> Double { Double(bin) * sampleRate / Double(frameSize) }
    /// Time of a frame's centre, in seconds.
    func time(ofFrame index: Int) -> Double { (Double(index * hop) + Double(frameSize) / 2) / sampleRate }
    func frameCount(for sampleCount: Int) -> Int { sampleCount < frameSize ? 0 : (sampleCount - frameSize) / hop + 1 }

    /// Calls `body` with each frame's magnitudes (normalised by the frame size).
    func forEachFrame(of signal: [Float], _ body: (Int, UnsafeBufferPointer<Float>) -> Void) {
        let half = frameSize / 2
        var windowed = [Float](repeating: 0, count: frameSize)
        var real = [Float](repeating: 0, count: half)
        var imag = [Float](repeating: 0, count: half)
        var magnitudes = [Float](repeating: 0, count: half)
        var scale = 1 / Float(frameSize)
        let count = frameCount(for: signal.count)
        signal.withUnsafeBufferPointer { input in
            for index in 0..<count {
                vDSP_vmul(input.baseAddress! + index * hop, 1, window, 1, &windowed, 1, vDSP_Length(frameSize))
                real.withUnsafeMutableBufferPointer { re in
                    imag.withUnsafeMutableBufferPointer { im in
                        var split = DSPSplitComplex(realp: re.baseAddress!, imagp: im.baseAddress!)
                        windowed.withUnsafeBufferPointer { w in
                            w.baseAddress!.withMemoryRebound(to: DSPComplex.self, capacity: half) {
                                vDSP_ctoz($0, 2, &split, 1, vDSP_Length(half))
                            }
                        }
                        vDSP_fft_zrip(setup, &split, 1, log2n, FFTDirection(FFT_FORWARD))
                        split.imagp[0] = 0   // bin 0 packs DC and Nyquist; keep DC only
                        vDSP_zvabs(&split, 1, &magnitudes, 1, vDSP_Length(half))
                    }
                }
                vDSP_vsmul(magnitudes, 1, &scale, &magnitudes, 1, vDSP_Length(half))
                magnitudes.withUnsafeBufferPointer { body(index, $0) }
            }
        }
    }
}
