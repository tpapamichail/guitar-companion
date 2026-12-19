#pragma once

#include "gc/audio/PlaybackEngine.h"
#include "gc/hosting/AudioThreadHandoff.h"
#include "gc/hosting/PluginSlot.h"
#include "gc/studio/InputSession.h"
#include "gc/studio/PitchDetector.h"
#include "gc/studio/RigChain.h"
#include "gc/studio/RigSettings.h"
#include "gc/studio/TakeAlignment.h"
#include "gc/studio/TakeRecorder.h"

#include <juce_audio_devices/juce_audio_devices.h>

#include <atomic>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gc::hosting
{
/** Real-time audio I/O for the player and the guitar rig (ARCHITECTURE decision 21,
    re-decided for the JUCE port): one juce::AudioDeviceManager and one device
    callback that renders

        output = PlaybackEngine + RigChain monitor (built-in effects → PluginSlot)

    and feeds the rig's capture to an attached TakeRecorder and its dry signal,
    through a lock-free FIFO, to a TunerStream that runs on the message thread
    (pollTuner()).

    The guitar input is optional: until setInputEnabled(true) the device opens
    no input channels and the player works alone (also on machines without any
    input). Enabling it opens exactly one input channel of the chosen input
    device (RigSettings::inputDeviceName / inputChannel), which restarts the
    device; the player keeps its position (decision 16).

    Clock. Take alignment uses the player's render clock as the capture clock:
    the input block of a callback is stamped with renderClock() before the
    player renders that callback's output, so input and output share one
    sample counter (no host time). With separate physical input and output
    devices JUCE runs them from one callback without sample-rate conversion; if
    their clocks drift, alignment drifts with them over long takes and the
    device may glitch. Use one interface for input and output (plan §6 #7).

    Threads. Everything except the device callback belongs to the message
    thread. The host must be destroyed (or close() called) before the
    PlaybackEngine it renders. */
class AudioHost final : private juce::AudioIODeviceCallback
{
public:
    /** Device state for the settings UI. */
    struct Status
    {
        bool isOpen = false;
        std::string deviceType;
        std::string outputDevice;
        /** Empty while the input is disabled. */
        std::string inputDevice;
        /** The device channel feeding the rig (0-based), or nullopt without input. */
        std::optional<int> inputChannel;
        /** Channels of the open input device (0 without input). */
        int inputChannelCount = 0;
        double sampleRate = 0;
        int bufferFrames = 0;
        int inputLatencyFrames = 0;
        int outputLatencyFrames = 0;
        std::vector<int> availableBufferSizes;
        std::vector<double> availableSampleRates;
    };

    /** Latency figures from what the device and the plug-in report. */
    struct Latency
    {
        double sampleRate = 0;
        int inputFrames = 0;
        int outputFrames = 0;
        int bufferFrames = 0;
        int pluginFrames = 0;
        /** Swift's GuitarRig.monitoringLatency: input + output + two buffers + plug-in. */
        double monitoringSeconds() const;
        /** Swift's GuitarRig.inputLatency. */
        double inputSeconds() const;
    };

    /** @param deviceTypes the device types to offer; empty = the platform's
        (CoreAudio, WASAPI/DirectSound/ASIO, ALSA/JACK). Tests pass their own. */
    explicit AudioHost (audio::PlaybackEngine& player,
                        std::vector<std::unique_ptr<juce::AudioIODeviceType>> deviceTypes = {});
    ~AudioHost() override;
    AudioHost (const AudioHost&) = delete;
    AudioHost& operator= (const AudioHost&) = delete;

    /** For the settings UI (juce::AudioDeviceSelectorComponent) and DeviceList. */
    juce::AudioDeviceManager& deviceManager() noexcept { return manager; }
    studio::RigChain& rig() noexcept { return rigChain; }
    PluginSlot& pluginSlot() noexcept { return slot; }

    // MARK: Device

    /** Opens the output device from `savedState` (the `audioDevice` setting,
        AudioDeviceManager state XML) or the defaults, and starts the callback.
        @returns an error message, empty on success. */
    juce::String open (const juce::String& savedState = {});
    /** Stops the callback and closes the device. */
    void close();
    /** The state to save as `audioDevice` (empty when nothing was chosen explicitly). */
    juce::String stateXml() const;

    juce::String setDeviceType (const juce::String& typeName);
    juce::String setOutputDevice (const juce::String& deviceName);
    /** The guitar input: device name (empty = the type's default input) and
        0-based channel (clamped to the device's channels). Takes effect now when
        the input is enabled, else on setInputEnabled(true). */
    juce::String setInput (const std::string& deviceName, int channel);
    juce::String setInputEnabled (bool enabled);
    bool isInputEnabled() const noexcept { return inputEnabled; }
    /** Nearest buffer size the device offers. */
    juce::String setBufferSize (int frames);
    /** Opening the device at the song's rate keeps unity playback bit-exact (WP5b). */
    juce::String setSampleRate (double sampleRate);
    /** Rig effects plus inputDeviceName, inputChannel and bufferFrames. */
    juce::String applyRigSettings (const RigSettings& settings);

    Status status() const;
    Latency latency() const;

    // MARK: Tuner

    /** Feed the rig's dry signal to the tuner (off by default). */
    void setTunerEnabled (bool enabled);
    /** Message thread (UI timer): analyses the dry input that arrived since the last call. */
    std::vector<studio::TunerStream::Update> pollTuner();

    // MARK: Takes

    /** The capture clock now: the player's render clock (device frames). */
    juce::int64 captureClock() const;
    /** Alignment of a take that starts now (WP5b/WP8 notes): startSample =
        captureClock(), songTimeAtStart = player.songTime(startSample) (nullopt when
        the player is stopped), output latency = device output latency +
        player.latencyFrames(), rate = player.rate(). */
    std::optional<studio::TakeAlignment> takeAlignment (double userCorrectionSeconds) const;
    /** Starts feeding the rig's capture to `recorder` from the next block on. */
    void attachRecorder (std::shared_ptr<studio::TakeRecorder> recorder);
    /** Stops feeding it; returns it once the audio thread is done with it (call finish() then). */
    std::shared_ptr<studio::TakeRecorder> detachRecorder();

    /** An InputSession input backed by this host: start() enables the input (and
        the tuner), stop() disables both, detachCapture() detaches the recorder.
        The host must outlive it. */
    std::shared_ptr<studio::SessionInput> makeSessionInput();

private:
    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                           float* const* outputChannelData, int numOutputChannels, int numSamples,
                                           const juce::AudioIODeviceCallbackContext& context) override;
    void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

    juce::String applyInputToSetup();
    void renderChunk (const float* input, float* const* outputs, int numOutputs, int offset, int frames) noexcept;

    audio::PlaybackEngine& player;
    juce::AudioDeviceManager manager;
    studio::RigChain rigChain;
    PluginSlot slot;

    // Message-thread state
    bool inputEnabled = false;
    std::string inputName;
    int inputChannel = 0;
    bool opened = false;
    std::unique_ptr<studio::TunerStream> tuner;

    // Shared
    std::atomic<bool> tunerOn { false };
    AudioThreadHandoff<studio::TakeRecorder> recorder;
    std::unique_ptr<juce::AbstractFifo> tunerFifo;
    std::vector<float> tunerBuffer;

    // Audio-thread buffers (sized in audioDeviceAboutToStart)
    int maxBlock = 0;
    juce::AudioBuffer<float> playerBuffer;
    std::vector<float> dry, captureLeft, captureRight, monitorLeft, monitorRight;
};
} // namespace gc::hosting
