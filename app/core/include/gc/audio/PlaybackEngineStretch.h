#pragma once

#include "gc/audio/Stretcher.h"

#include "gc/support/Warnings.h"

#include <juce_audio_basics/juce_audio_basics.h>

namespace gc::audio::detail
{
/** The single time-pitch unit of PlaybackEngine (ARCHITECTURE decision 13) and the
    buffers it needs, for one combination of song rate, device rate and device
    block size. Built (and allocated) on the message thread; used by the render
    thread only, through the graph that holds it.

    Rates. The stretcher consumes song frames and produces device frames, so it also
    converts a song rate S to a device rate D: `step` = rate · S / D song frames per
    device frame, and the transposition gets `compensation` = 12 · log2(S / D)
    semitones so that the pitch is unchanged. Only S == D at speed 1 and pitch 0
    bypasses it (bit-exact). */
class StretchStage
{
public:
    StretchStage (double songRate, double deviceRate, int maxBlockFrames);

    GC_BEGIN_EXACT_FLOAT_COMPARE
    bool matches (double songRate, double deviceRate, int maxBlockFrames) const noexcept
    {
        return songRate == song && deviceRate == device && maxBlockFrames == maxBlock;
    }
    GC_END_EXACT_FLOAT_COMPARE

    /** Song frames per device frame at speed 1. */
    double ratio() const noexcept { return song / device; }
    /** Semitones that undo the pitch change of playing song frames at the device rate. */
    float compensation() const noexcept { return compensationSemitones; }
    /** Input frames the stretcher reads ahead of its output at `step` once settled. */
    double settledLead (double step) const noexcept { return inLatency + step * outLatency; }
    /** Frames every input and lane buffer holds. */
    int capacity() const noexcept { return frames; }

    Stretcher stretcher;
    juce::AudioBuffer<float> input; ///< 2 × capacity(): the submix the stretcher reads
    juce::AudioBuffer<float> lanes; ///< 2 × capacity(): one lane's audio before gain/pan

private:
    double song, device;
    int maxBlock;
    float compensationSemitones;
    int inLatency = 0, outLatency = 0;
    int frames = 0;
};
} // namespace gc::audio::detail
