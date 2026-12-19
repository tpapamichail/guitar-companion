#pragma once

#include "gc/hosting/AudioThreadHandoff.h"
#include "gc/studio/RigChain.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace gc::hosting
{
/** The rig's plug-in insert: hosts one juce::AudioPluginInstance behind
    studio::RigInsert and swaps instances without blocking the audio thread.

    Install it once with `rig.setInsert (&slot)`; load()/clear() then change the
    plug-in while audio runs. The old instance is destroyed only after every
    block that started with it has finished (AudioThreadHandoff), on the message
    thread. An empty slot passes the signal through.

    The plug-in gets a stereo layout when it supports one, else mono in/out or
    mono in/stereo out (the rig's left/right are averaged into a mono input).
    load(), clear(), prepare() and instance() belong to the message thread. */
class PluginSlot final : public studio::RigInsert
{
public:
    PluginSlot();
    ~PluginSlot() override;
    PluginSlot (const PluginSlot&) = delete;
    PluginSlot& operator= (const PluginSlot&) = delete;

    /** Prepares the current instance (and later loads) for this rate and block size.
        Called by RigChain::prepare while the device is stopped. */
    void prepare (double sampleRate, int maxBlockFrames) override;
    /** Audio thread. Never allocates; uses a try-lock on the plug-in's callback
        lock and passes the signal through when it is busy. */
    void process (float* left, float* right, int frames) noexcept override;
    /** The plug-in's reported latency (0 when empty). */
    int latencySamples() const override;

    /** Prepares `instance` and swaps it in (nullptr clears the slot).
        @returns false (and keeps the previous plug-in) when the plug-in supports
        neither a stereo nor a mono layout. */
    bool load (std::unique_ptr<juce::AudioPluginInstance> instance);
    void clear();

    /** The hosted plug-in, for its editor (WP17: createEditorIfNeeded()) and its
        parameters; nullptr when empty. Message thread. */
    juce::AudioPluginInstance* instance() const;
    bool isEmpty() const { return instance() == nullptr; }

private:
    struct Hosted;
    static void prepareHosted (Hosted& hosted, double sampleRate, int maxBlockFrames);

    AudioThreadHandoff<Hosted> hosted;
    double rate = 0;
    int maxBlock = 0;
};
} // namespace gc::hosting
