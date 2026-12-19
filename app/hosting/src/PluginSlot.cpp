#include "gc/hosting/PluginSlot.h"

#include <algorithm>

namespace gc::hosting
{
struct PluginSlot::Hosted
{
    std::unique_ptr<juce::AudioPluginInstance> plugin;
    juce::AudioBuffer<float> scratch;
    juce::MidiBuffer midi;
    int inputs = 0;  ///< main input bus channels (1 or 2)
    int outputs = 0; ///< main output bus channels (1 or 2)
    int blockFrames = 0;

    ~Hosted()
    {
        if (plugin != nullptr)
            plugin->releaseResources();
    }
};

namespace
{
    using Layout = juce::AudioProcessor::BusesLayout;

    Layout layout (const juce::AudioChannelSet& in, const juce::AudioChannelSet& out)
    {
        Layout result;
        result.inputBuses.add (in);
        result.outputBuses.add (out);
        return result;
    }

    /** Stereo, else mono, else mono in / stereo out. False when none is supported. */
    bool chooseLayout (juce::AudioPluginInstance& plugin)
    {
        const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
        if (plugin.getBusCount (true) < 1 || plugin.getBusCount (false) < 1)
            return false;
        for (const auto& candidate : { layout (stereo, stereo), layout (mono, mono), layout (mono, stereo) })
        {
            auto wanted = plugin.getBusesLayout();
            wanted.inputBuses.getReference (0) = candidate.inputBuses[0];
            wanted.outputBuses.getReference (0) = candidate.outputBuses[0];
            // Leave side-chains and extra buses as they are, but disabled where allowed.
            for (int bus = 1; bus < wanted.inputBuses.size(); ++bus)
                wanted.inputBuses.getReference (bus) = juce::AudioChannelSet::disabled();
            for (int bus = 1; bus < wanted.outputBuses.size(); ++bus)
                wanted.outputBuses.getReference (bus) = juce::AudioChannelSet::disabled();
            if (plugin.checkBusesLayoutSupported (wanted) && plugin.setBusesLayout (wanted))
                return true;
        }
        return false;
    }
} // namespace

PluginSlot::PluginSlot() = default;

PluginSlot::~PluginSlot() = default;

void PluginSlot::prepareHosted (Hosted& hosted, double sampleRate, int maxBlockFrames)
{
    auto& plugin = *hosted.plugin;
    plugin.releaseResources();
    plugin.setRateAndBufferSizeDetails (sampleRate, maxBlockFrames);
    plugin.prepareToPlay (sampleRate, maxBlockFrames);
    hosted.inputs = plugin.getMainBusNumInputChannels();
    hosted.outputs = plugin.getMainBusNumOutputChannels();
    const int channels = std::max ({ 2, plugin.getTotalNumInputChannels(), plugin.getTotalNumOutputChannels() });
    hosted.scratch.setSize (channels, maxBlockFrames);
    hosted.midi.ensureSize (2048);
    hosted.blockFrames = maxBlockFrames;
}

void PluginSlot::prepare (double sampleRate, int maxBlockFrames)
{
    rate = sampleRate;
    maxBlock = maxBlockFrames;
    // The device is stopped while the rig prepares, so the instance is not in use.
    if (auto* current = hosted.get())
        prepareHosted (*current, rate, maxBlock);
}

bool PluginSlot::load (std::unique_ptr<juce::AudioPluginInstance> instance)
{
    if (instance == nullptr)
    {
        clear();
        return true;
    }
    if (! chooseLayout (*instance))
        return false;
    auto next = std::make_shared<Hosted>();
    next->plugin = std::move (instance);
    if (maxBlock > 0)
        prepareHosted (*next, rate, maxBlock);
    else
        prepareHosted (*next, next->plugin->getSampleRate() > 0 ? next->plugin->getSampleRate() : 48000.0,
                       std::max (64, next->plugin->getBlockSize()));
    hosted.exchange (std::move (next)); // the previous instance is destroyed here, on the message thread
    return true;
}

void PluginSlot::clear() { hosted.exchange (nullptr); }

juce::AudioPluginInstance* PluginSlot::instance() const
{
    auto* current = hosted.get();
    return current != nullptr ? current->plugin.get() : nullptr;
}

int PluginSlot::latencySamples() const
{
    auto* plugin = instance();
    return plugin != nullptr ? std::max (0, plugin->getLatencySamples()) : 0;
}

void PluginSlot::process (float* left, float* right, int frames) noexcept
{
    AudioThreadHandoff<Hosted>::Reader reader (hosted);
    if (! reader)
        return;
    auto& h = *reader.get();
    auto& plugin = *h.plugin;
    const juce::ScopedTryLock lock (plugin.getCallbackLock());
    if (! lock.isLocked())
        return; // busy (e.g. the plug-in changes its state): keep the dry signal for this block
    if (plugin.isSuspended())
    {
        juce::FloatVectorOperations::clear (left, frames);
        juce::FloatVectorOperations::clear (right, frames);
        return;
    }

    for (int done = 0; done < frames;)
    {
        const int count = std::min (frames - done, h.blockFrames);
        float* l = left + done;
        float* r = right + done;
        h.scratch.clear();
        if (h.inputs >= 2)
        {
            h.scratch.copyFrom (0, 0, l, count);
            h.scratch.copyFrom (1, 0, r, count);
        }
        else
        {
            h.scratch.copyFrom (0, 0, l, count, 0.5f);
            h.scratch.addFrom (0, 0, r, count, 0.5f);
        }
        juce::AudioBuffer<float> block (h.scratch.getArrayOfWritePointers(), h.scratch.getNumChannels(), count);
        h.midi.clear();
        plugin.processBlock (block, h.midi);
        juce::FloatVectorOperations::copy (l, block.getReadPointer (0), count);
        juce::FloatVectorOperations::copy (r, block.getReadPointer (h.outputs >= 2 ? 1 : 0), count);
        done += count;
    }
}
} // namespace gc::hosting
