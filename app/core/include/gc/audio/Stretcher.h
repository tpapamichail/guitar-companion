#pragma once

#include "gc/audio/AudioFileIO.h"

#include <juce_core/juce_core.h>

#include <memory>

namespace gc::audio
{
/** Time-stretch and pitch-shift with Signalsmith Stretch (replaces
    AVAudioUnitTimePitch; ARCHITECTURE decision 13).

    Streaming use (the playback engine): prepare() off the audio thread, then
    reset() + outputSeek() on every start/seek and process() per block, where
    rate = inputFrames / outputFrames. process() does not allocate once
    prepared.

    Offline use: processFile() renders a whole file with latency compensation. */
class Stretcher
{
public:
    /** Offline limits (wider than the player's: recorded takes are converted back by 1/rate). */
    static constexpr double minOfflineRate = 0.25, maxOfflineRate = 4.0;
    static constexpr double maxOfflineSemitones = 24.0;

    /** A fixed seed keeps the output reproducible. */
    explicit Stretcher (long seed = 0x4743);
    ~Stretcher();
    Stretcher (const Stretcher&) = delete;
    Stretcher& operator= (const Stretcher&) = delete;

    /** Allocates; call off the audio thread. Uses Signalsmith's default preset. */
    void prepare (int channels, double sampleRate, int maxBlockFrames);
    int numChannels() const { return channelCount; }

    void setTransposeSemitones (float semitones);
    /** Clears all internal state (no output from earlier input remains). */
    void reset();

    int inputLatency() const;
    int outputLatency() const;
    /** Input frames outputSeek() needs at `rate`: inputLatency + rate · outputLatency. */
    int outputSeekLength (double rate) const;
    /** After reset(): consumes `inputFrames` (= outputSeekLength(rate)) so that the next
        process() output starts exactly at the first of those frames. */
    void outputSeek (const float* const* inputs, int inputFrames);
    /** Consumes `inputFrames` per channel and produces `outputFrames`. */
    void process (const float* const* inputs, int inputFrames, float* const* outputs, int outputFrames);

    /** Renders `source` at `rate` (clamped to 0.25…4) and `semitones` (clamped to ±24)
        into `destination` (replaced), aligned with the input and exactly
        round(length / rate) frames long. Returns the output peak.
        @throws std::runtime_error when the source cannot be read or the destination written. */
    static float processFile (const juce::File& source, const juce::File& destination, double rate, double semitones,
                              const WriterSpec& spec);

private:
    struct Engine;
    std::unique_ptr<Engine> engine;
    int channelCount = 0;
};
} // namespace gc::audio
