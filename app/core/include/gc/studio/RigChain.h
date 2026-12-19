#pragma once

#include "gc/studio/RigSettings.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>
#include <functional>
#include <memory>
#include <vector>

namespace gc::studio
{
/** An effect inserted after the built-in chain (WP9's PluginSlot hosts a
    plug-in behind this interface). process() runs on the audio thread. */
class RigInsert
{
public:
    virtual ~RigInsert() = default;
    /** Called by RigChain::prepare (off the audio thread) and when inserted into a prepared chain. */
    virtual void prepare (double sampleRate, int maxBlockFrames) = 0;
    /** Processes the stereo block in place. Must not block or allocate. */
    virtual void process (float* left, float* right, int frames) noexcept = 0;
    /** Extra delay the insert adds (frames). */
    virtual int latencySamples() const { return 0; }
};

/** Where RigChain::process writes one block. All pointers must hold `frames` samples. */
struct RigBuffers
{
    /** Guitar after gain and tone, before drive and ambience, mono: the tuner's input. */
    float* dry = nullptr;
    /** Processed guitar (stereo), what a take records (independent of monitoring). */
    float* capture[2] = { nullptr, nullptr };
    /** What the player hears: capture × output volume, or silence when monitoring is off. */
    float* monitor[2] = { nullptr, nullptr };
};

/** The guitar rig's built-in effects, device-independent (port of the DSP part
    of GuitarRig.swift): input gain + tone EQ (low shelf 100 Hz, peak 800 Hz
    1.5 octaves, high shelf 3.2 kHz) → drive (cubic waveshaper, pre-gain
    −12…+12 dB, wet min(1, 0.4 + drive)) → delay (6 kHz low-passed repeats) →
    reverb (medium room) → optional insert → monitor volume.

    The sound differs from Apple's units; the behaviour (unity when flat,
    bypass at 0, levels) is what the tests pin. */
class RigChain
{
public:
    RigChain();
    ~RigChain();
    RigChain (const RigChain&) = delete;
    RigChain& operator= (const RigChain&) = delete;

    /** Allocates; call off the audio thread, before process(). */
    void prepare (double sampleRate, int maxBlockFrames);
    double sampleRate() const { return rate; }

    /** Any thread but the audio thread. Values are clamped; the audio thread
        picks them up at its next block without locking. */
    void setSettings (const RigSettings& settings);
    /** The last settings passed to setSettings (clamped). */
    RigSettings settings() const;

    /** The insert after the built-in effects (nullptr removes it). The chain
        prepares it when already prepared. The caller keeps it alive until a
        later block has started without it (WP9 swaps instances safely). */
    void setInsert (RigInsert* insert);
    /** Delay added by the insert (the built-in effects add none). */
    int latencySamples() const;

    /** Clears delay and reverb tails. Not on the audio thread while process() runs. */
    void reset();

    /** Audio thread: processes `frames` mono input samples. Never locks or allocates. */
    void process (const float* input, const RigBuffers& output, int frames) noexcept;

    struct OfflineRender
    {
        juce::AudioBuffer<float> monitor;
        juce::AudioBuffer<float> capture;
        std::vector<float> dry;
    };
    /** Test hook like GuitarRig(offlineInput:): renders `seconds` in 1024-frame
        blocks, pulling mono input from `pull (destination, frames)`. Prepares
        the chain first if needed. */
    OfflineRender renderOffline (const std::function<void (float*, int)>& pull, double seconds);

private:
    struct Dsp;
    std::unique_ptr<Dsp> dsp;
    double rate = 0;
    int maxBlock = 0;
    RigSettings current;
    std::atomic<RigInsert*> insert { nullptr };
};
} // namespace gc::studio
