// A deterministic audio device type for the hosting tests: no hardware, no
// realtime thread. The test drives the device callback itself with pump(),
// through the real juce::AudioDeviceManager (which wraps our callback).
#pragma once

#include <juce_audio_devices/juce_audio_devices.h>

#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace gc::test
{
/** Input signal: sample `frame` (device clock, counted from the device's first
    pumped frame) of input `channel`. */
using InputSignal = std::function<float (int channel, juce::int64 frame, double sampleRate)>;

class ManualDevice final : public juce::AudioIODevice
{
public:
    ManualDevice (const juce::String& outputName, const juce::String& inputName, int inputChannels,
                  const juce::String& deviceTypeName)
        : AudioIODevice (outputName.isNotEmpty() ? outputName : inputName, deviceTypeName),
          output (outputName), input (inputName), inputChannelCount (inputName.isNotEmpty() ? inputChannels : 0)
    {
    }

    ~ManualDevice() override { close(); }

    static constexpr int inputLatency = 32, outputLatency = 64;

    juce::StringArray getOutputChannelNames() override
    {
        return output.isNotEmpty() ? juce::StringArray { "Left", "Right" } : juce::StringArray {};
    }

    juce::StringArray getInputChannelNames() override
    {
        juce::StringArray names;
        for (int c = 0; c < inputChannelCount; ++c)
            names.add ("In " + juce::String (c + 1));
        return names;
    }

    juce::Array<double> getAvailableSampleRates() override { return { 44100.0, 48000.0 }; }
    juce::Array<int> getAvailableBufferSizes() override { return { 64, 128, 256, 512 }; }
    int getDefaultBufferSize() override { return 128; }

    juce::String open (const juce::BigInteger& inputChannels, const juce::BigInteger& outputChannels,
                       double sampleRate, int bufferSizeSamples) override
    {
        activeInputs = inputChannels;
        activeInputs.setRange (inputChannelCount, juce::jmax (0, activeInputs.getHighestBit() + 1), false);
        activeOutputs = outputChannels;
        activeOutputs.setRange (2, juce::jmax (0, activeOutputs.getHighestBit() + 1), false);
        rate = sampleRate > 0 ? sampleRate : 48000.0;
        bufferSize = bufferSizeSamples > 0 ? bufferSizeSamples : getDefaultBufferSize();
        opened = true;
        ++openCount;
        return {};
    }

    void close() override
    {
        stop();
        opened = false;
    }

    bool isOpen() override { return opened; }

    void start (juce::AudioIODeviceCallback* newCallback) override
    {
        if (newCallback == nullptr || callback != nullptr)
            return;
        newCallback->audioDeviceAboutToStart (this);
        callback = newCallback;
    }

    void stop() override
    {
        if (auto* old = std::exchange (callback, nullptr))
            old->audioDeviceStopped();
    }

    bool isPlaying() override { return callback != nullptr; }
    juce::String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return bufferSize; }
    double getCurrentSampleRate() override { return rate; }
    int getCurrentBitDepth() override { return 32; }
    juce::BigInteger getActiveOutputChannels() const override { return activeOutputs; }
    juce::BigInteger getActiveInputChannels() const override { return activeInputs; }
    int getOutputLatencyInSamples() override { return outputLatency; }
    int getInputLatencyInSamples() override { return inputLatency; }

    /** Runs `blocks` device callbacks of the current buffer size and appends the
        output channels to `recorded`. */
    void pump (int blocks, const InputSignal& signal, juce::AudioBuffer<float>* recorded = nullptr)
    {
        const int numIn = activeInputs.countNumberOfSetBits();
        const int numOut = activeOutputs.countNumberOfSetBits();
        juce::AudioBuffer<float> in (juce::jmax (1, numIn), bufferSize), out (juce::jmax (1, numOut), bufferSize);
        for (int b = 0; b < blocks && callback != nullptr; ++b)
        {
            in.clear();
            int slot = 0;
            for (int c = 0; c <= activeInputs.getHighestBit(); ++c)
            {
                if (! activeInputs[c])
                    continue;
                for (int n = 0; n < bufferSize; ++n)
                    in.setSample (slot, n, signal ? signal (c, deviceFrame + n, rate) : 0.0f);
                ++slot;
            }
            out.clear();
            callback->audioDeviceIOCallbackWithContext (in.getArrayOfReadPointers(), numIn, out.getArrayOfWritePointers(),
                                                        numOut, bufferSize, {});
            deviceFrame += bufferSize;
            if (recorded != nullptr && numOut > 0)
            {
                const int start = recorded->getNumSamples();
                recorded->setSize (numOut, start + bufferSize, true, true, true);
                for (int c = 0; c < numOut; ++c)
                    recorded->copyFrom (c, start, out, c, 0, bufferSize);
            }
        }
    }

    const juce::String output, input;
    const int inputChannelCount;
    juce::int64 deviceFrame = 0;
    int openCount = 0;

private:
    juce::AudioIODeviceCallback* callback = nullptr;
    juce::BigInteger activeInputs, activeOutputs;
    double rate = 48000;
    int bufferSize = 128;
    bool opened = false;
};

/** One output ("GC Test Output") and two inputs: "GC Test Input" (2 channels,
    the default) and "GC Test Mic" (1 channel). */
class ManualDeviceType final : public juce::AudioIODeviceType
{
public:
    static constexpr const char* name = "GC Test";

    ManualDeviceType() : AudioIODeviceType (name) {}

    void scanForDevices() override {}

    juce::StringArray getDeviceNames (bool wantInputNames) const override
    {
        if (wantInputNames)
            return { "GC Test Input", "GC Test Mic" };
        return { "GC Test Output" };
    }

    int getDefaultDeviceIndex (bool) const override { return 0; }

    int getIndexOfDevice (juce::AudioIODevice* device, bool asInput) const override
    {
        auto* manual = dynamic_cast<ManualDevice*> (device);
        if (manual == nullptr)
            return -1;
        return getDeviceNames (asInput).indexOf (asInput ? manual->input : manual->output);
    }

    bool hasSeparateInputsAndOutputs() const override { return true; }

    juce::AudioIODevice* createDevice (const juce::String& outputDeviceName, const juce::String& inputDeviceName) override
    {
        if (outputDeviceName.isNotEmpty() && ! getDeviceNames (false).contains (outputDeviceName))
            return nullptr;
        if (inputDeviceName.isNotEmpty() && ! getDeviceNames (true).contains (inputDeviceName))
            return nullptr;
        const int channels = inputDeviceName == "GC Test Mic" ? 1 : 2;
        auto* device = new ManualDevice (outputDeviceName, inputDeviceName, channels, getTypeName());
        return device;
    }
};

/** The device the manager currently has open (a ManualDevice), or nullptr. */
inline ManualDevice* currentManualDevice (juce::AudioDeviceManager& manager)
{
    return dynamic_cast<ManualDevice*> (manager.getCurrentAudioDevice());
}

inline std::vector<std::unique_ptr<juce::AudioIODeviceType>> manualDeviceTypes()
{
    std::vector<std::unique_ptr<juce::AudioIODeviceType>> types;
    types.push_back (std::make_unique<ManualDeviceType>());
    return types;
}
} // namespace gc::test
