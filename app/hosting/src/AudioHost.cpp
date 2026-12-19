#include "gc/hosting/AudioHost.h"

#include "gc/hosting/DeviceList.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace gc::hosting
{
namespace
{
    /** Dry samples the tuner FIFO holds (about 5 s at 48 kHz); allocated once. */
    constexpr int tunerFifoFrames = 1 << 18;

    int inputChannelCount (juce::AudioDeviceManager& manager, const juce::String& deviceName)
    {
        auto* type = manager.getCurrentDeviceTypeObject();
        if (type == nullptr || deviceName.isEmpty())
            return 0;
        const auto output = type->hasSeparateInputsAndOutputs() ? juce::String() : deviceName;
        std::unique_ptr<juce::AudioIODevice> device (type->createDevice (output, deviceName));
        return device != nullptr ? device->getInputChannelNames().size() : 0;
    }

    template <typename T>
    T nearest (const juce::Array<T>& available, T wanted)
    {
        if (available.isEmpty())
            return wanted;
        T best = available.getFirst();
        for (const auto value : available)
            if (std::abs (static_cast<double> (value - wanted)) < std::abs (static_cast<double> (best - wanted)))
                best = value;
        return best;
    }

    class HostSessionInput final : public studio::SessionInput
    {
    public:
        explicit HostSessionInput (AudioHost& h) : host (h) {}

        void start() override
        {
            const auto error = host.setInputEnabled (true);
            if (error.isNotEmpty())
                throw std::runtime_error (error.toStdString());
            host.setTunerEnabled (true);
        }

        void stop() override
        {
            host.setTunerEnabled (false);
            host.detachRecorder();
            host.setInputEnabled (false);
        }

        void detachCapture() override { host.detachRecorder(); }
        void detachTuner() override { host.setTunerEnabled (false); }

    private:
        AudioHost& host;
    };
} // namespace

double AudioHost::Latency::monitoringSeconds() const
{
    if (sampleRate <= 0)
        return 0;
    return (inputFrames + outputFrames + 2.0 * bufferFrames + pluginFrames) / sampleRate;
}

double AudioHost::Latency::inputSeconds() const { return sampleRate > 0 ? inputFrames / sampleRate : 0; }

AudioHost::AudioHost (audio::PlaybackEngine& p, std::vector<std::unique_ptr<juce::AudioIODeviceType>> types)
    : player (p), tunerFifo (std::make_unique<juce::AbstractFifo> (tunerFifoFrames)),
      tunerBuffer (static_cast<std::size_t> (tunerFifoFrames))
{
    for (auto& type : types)
        manager.addAudioDeviceType (std::move (type));
    rigChain.setInsert (&slot);
}

AudioHost::~AudioHost()
{
    close();
    rigChain.setInsert (nullptr);
}

// MARK: - Device

juce::String AudioHost::open (const juce::String& savedState)
{
    close();
    const auto xml = savedState.isNotEmpty() ? juce::parseXML (savedState) : nullptr;
    auto error = manager.initialise (0, 2, xml.get(), true);
    if (error.isEmpty())
        error = applyInputToSetup();
    manager.addAudioCallback (this);
    opened = true;
    return error;
}

void AudioHost::close()
{
    if (! opened)
        return;
    manager.removeAudioCallback (this);
    manager.closeAudioDevice();
    opened = false;
}

juce::String AudioHost::stateXml() const
{
    const auto xml = manager.createStateXml();
    return xml != nullptr ? xml->toString() : juce::String();
}

juce::String AudioHost::setDeviceType (const juce::String& typeName)
{
    manager.setCurrentAudioDeviceType (typeName, true);
    if (manager.getCurrentAudioDeviceType() != typeName)
        return "Unknown audio device type: " + typeName;
    return applyInputToSetup();
}

juce::String AudioHost::setOutputDevice (const juce::String& deviceName)
{
    auto setup = manager.getAudioDeviceSetup();
    setup.outputDeviceName = deviceName;
    return manager.setAudioDeviceSetup (setup, true);
}

juce::String AudioHost::setInput (const std::string& deviceName, int channel)
{
    inputName = deviceName;
    inputChannel = std::max (0, channel);
    return applyInputToSetup();
}

juce::String AudioHost::setInputEnabled (bool enabled)
{
    inputEnabled = enabled;
    return applyInputToSetup();
}

juce::String AudioHost::applyInputToSetup()
{
    if (manager.getCurrentDeviceTypeObject() == nullptr)
        return {};
    auto setup = manager.getAudioDeviceSetup();
    const auto before = setup;
    setup.useDefaultInputChannels = false;
    setup.inputChannels.clear();
    if (inputEnabled)
    {
        juce::String name (inputName);
        auto channels = inputChannelCount (manager, name);
        if (channels == 0) // unknown or vanished device: the system default
        {
            name = DeviceList::defaultInputName (manager);
            channels = inputChannelCount (manager, name);
        }
        if (channels == 0)
            return "No audio input is available.";
        setup.inputDeviceName = name;
        setup.inputChannels.setBit (std::clamp (inputChannel, 0, channels - 1));
    }
    else
    {
        setup.inputDeviceName = {};
    }
    if (setup == before && manager.getCurrentAudioDevice() != nullptr)
        return {};
    return manager.setAudioDeviceSetup (setup, true);
}

juce::String AudioHost::setBufferSize (int frames)
{
    auto* device = manager.getCurrentAudioDevice();
    if (device == nullptr)
        return "No audio device is open.";
    auto setup = manager.getAudioDeviceSetup();
    setup.bufferSize = nearest (device->getAvailableBufferSizes(), frames);
    if (setup.bufferSize == device->getCurrentBufferSizeSamples())
        return {};
    return manager.setAudioDeviceSetup (setup, true);
}

juce::String AudioHost::setSampleRate (double sampleRate)
{
    auto* device = manager.getCurrentAudioDevice();
    if (device == nullptr)
        return "No audio device is open.";
    auto setup = manager.getAudioDeviceSetup();
    setup.sampleRate = nearest (device->getAvailableSampleRates(), sampleRate);
    if (juce::exactlyEqual (setup.sampleRate, device->getCurrentSampleRate()))
        return {};
    return manager.setAudioDeviceSetup (setup, true);
}

juce::String AudioHost::applyRigSettings (const RigSettings& settings)
{
    rigChain.setSettings (settings);
    const auto clamped = rigChain.settings();
    inputName = clamped.inputDeviceName.value_or (std::string());
    inputChannel = std::max (0, clamped.inputChannel);
    auto error = applyInputToSetup();
    if (error.isEmpty() && manager.getCurrentAudioDevice() != nullptr)
        error = setBufferSize (clamped.bufferFrames);
    return error;
}

AudioHost::Status AudioHost::status() const
{
    Status s;
    auto* device = manager.getCurrentAudioDevice();
    if (device == nullptr)
        return s;
    const auto setup = manager.getAudioDeviceSetup();
    s.isOpen = device->isOpen();
    s.deviceType = manager.getCurrentAudioDeviceType().toStdString();
    s.outputDevice = setup.outputDeviceName.toStdString();
    const auto active = device->getActiveInputChannels();
    if (! active.isZero())
    {
        s.inputDevice = setup.inputDeviceName.toStdString();
        s.inputChannel = active.getHighestBit();
        s.inputChannelCount = device->getInputChannelNames().size();
        s.inputLatencyFrames = device->getInputLatencyInSamples();
    }
    s.sampleRate = device->getCurrentSampleRate();
    s.bufferFrames = device->getCurrentBufferSizeSamples();
    s.outputLatencyFrames = device->getOutputLatencyInSamples();
    for (const auto size : device->getAvailableBufferSizes())
        s.availableBufferSizes.push_back (size);
    for (const auto rate : device->getAvailableSampleRates())
        s.availableSampleRates.push_back (rate);
    return s;
}

AudioHost::Latency AudioHost::latency() const
{
    const auto s = status();
    Latency l;
    l.sampleRate = s.sampleRate;
    l.inputFrames = s.inputLatencyFrames;
    l.outputFrames = s.outputLatencyFrames;
    l.bufferFrames = s.bufferFrames;
    l.pluginFrames = rigChain.latencySamples();
    return l;
}

// MARK: - Tuner

void AudioHost::setTunerEnabled (bool enabled)
{
    if (enabled && ! tunerOn.load())
    {
        // Start from fresh input: drop what may have queued before.
        tunerFifo->reset();
        if (tuner != nullptr)
            tuner = std::make_unique<studio::TunerStream> (tuner->sampleRate());
    }
    tunerOn = enabled;
}

std::vector<studio::TunerStream::Update> AudioHost::pollTuner()
{
    std::vector<studio::TunerStream::Update> updates;
    if (tuner == nullptr)
        return updates;
    for (;;)
    {
        const auto scope = tunerFifo->read (tunerFifo->getNumReady());
        if (scope.blockSize1 + scope.blockSize2 == 0)
            break;
        if (! tunerOn)
            continue; // discard what arrived before the tuner was switched off
        for (const auto& [start, size] : { std::pair { scope.startIndex1, scope.blockSize1 },
                                           std::pair { scope.startIndex2, scope.blockSize2 } })
            if (size > 0)
                for (auto& update : tuner->feed (tunerBuffer.data() + start, size))
                    updates.push_back (update);
    }
    return updates;
}

// MARK: - Takes

juce::int64 AudioHost::captureClock() const { return player.renderClock(); }

std::optional<studio::TakeAlignment> AudioHost::takeAlignment (double userCorrectionSeconds) const
{
    const auto start = captureClock();
    const auto songTime = player.songTime (start);
    if (! songTime)
        return std::nullopt;
    const auto l = latency();
    studio::TakeAlignment alignment;
    alignment.sampleRate = l.sampleRate;
    alignment.startSample = start;
    alignment.songTimeAtStart = *songTime;
    alignment.rate = player.rate();
    alignment.inputLatencySamples = l.inputFrames;
    alignment.outputLatencySamples = l.outputFrames + player.latencyFrames();
    alignment.userCorrectionSeconds = userCorrectionSeconds;
    return alignment;
}

void AudioHost::attachRecorder (std::shared_ptr<studio::TakeRecorder> newRecorder)
{
    recorder.exchange (std::move (newRecorder));
}

std::shared_ptr<studio::TakeRecorder> AudioHost::detachRecorder() { return recorder.exchange (nullptr); }

std::shared_ptr<studio::SessionInput> AudioHost::makeSessionInput() { return std::make_shared<HostSessionInput> (*this); }

// MARK: - Device callback

void AudioHost::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    const auto rate = device->getCurrentSampleRate();
    maxBlock = std::max (1, device->getCurrentBufferSizeSamples());
    player.prepareToPlay (rate, maxBlock);
    player.setDeviceLatencyFrames (device->getOutputLatencyInSamples());
    rigChain.prepare (rate, maxBlock);

    playerBuffer.setSize (2, maxBlock);
    for (auto* buffer : { &dry, &captureLeft, &captureRight, &monitorLeft, &monitorRight })
        buffer->assign (static_cast<std::size_t> (maxBlock), 0.0f);

    tunerFifo->reset();
    if (tuner == nullptr || ! juce::exactlyEqual (tuner->sampleRate(), rate))
        tuner = std::make_unique<studio::TunerStream> (rate);
}

void AudioHost::audioDeviceStopped() { player.releaseResources(); }

void AudioHost::audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                                  float* const* outputChannelData, int numOutputChannels,
                                                  int numSamples, const juce::AudioIODeviceCallbackContext&)
{
    const float* input = numInputChannels > 0 ? inputChannelData[0] : nullptr;
    for (int offset = 0; offset < numSamples;)
    {
        const int frames = std::min (numSamples - offset, maxBlock);
        renderChunk (input != nullptr ? input + offset : nullptr, outputChannelData, numOutputChannels, offset, frames);
        offset += frames;
    }
}

void AudioHost::renderChunk (const float* input, float* const* outputs, int numOutputs, int offset, int frames) noexcept
{
    // The input of this chunk and the output the player renders now share one clock sample.
    const auto clock = player.renderClock();
    player.render (playerBuffer, 0, frames);

    const bool rigRuns = input != nullptr;
    if (rigRuns)
    {
        studio::RigBuffers buffers;
        buffers.dry = dry.data();
        buffers.capture[0] = captureLeft.data();
        buffers.capture[1] = captureRight.data();
        buffers.monitor[0] = monitorLeft.data();
        buffers.monitor[1] = monitorRight.data();
        rigChain.process (input, buffers, frames);

        {
            AudioThreadHandoff<studio::TakeRecorder>::Reader take (recorder);
            if (take)
            {
                const float* capture[2] = { captureLeft.data(), captureRight.data() };
                take->append (capture, 2, frames, clock);
            }
        }

        if (tunerOn.load (std::memory_order_relaxed))
        {
            // Drops what does not fit: the tuner only needs the latest input.
            const auto scope = tunerFifo->write (std::min (frames, tunerFifo->getFreeSpace()));
            if (scope.blockSize1 > 0)
                std::copy_n (dry.data(), scope.blockSize1, tunerBuffer.data() + scope.startIndex1);
            if (scope.blockSize2 > 0)
                std::copy_n (dry.data() + scope.blockSize1, scope.blockSize2, tunerBuffer.data() + scope.startIndex2);
        }
    }

    const float* left = playerBuffer.getReadPointer (0);
    const float* right = playerBuffer.getReadPointer (1);
    for (int channel = 0; channel < numOutputs; ++channel)
    {
        float* out = outputs[channel];
        if (out == nullptr)
            continue;
        out += offset;
        if (numOutputs == 1)
        {
            for (int i = 0; i < frames; ++i)
                out[i] = 0.5f * (left[i] + right[i]);
            if (rigRuns)
                for (int i = 0; i < frames; ++i)
                    out[i] += 0.5f * (monitorLeft[static_cast<std::size_t> (i)] + monitorRight[static_cast<std::size_t> (i)]);
        }
        else if (channel < 2)
        {
            juce::FloatVectorOperations::copy (out, channel == 0 ? left : right, frames);
            if (rigRuns)
                juce::FloatVectorOperations::add (out, (channel == 0 ? monitorLeft : monitorRight).data(), frames);
        }
        else
        {
            juce::FloatVectorOperations::clear (out, frames);
        }
    }
}
} // namespace gc::hosting
