#pragma once

#include "gc/app/AppController.h"
#include "gc/app/AppControllerSupport.h"
#include "gc/domain/PracticeStats.h"
#include "gc/studio/InputSession.h"
#include "gc/studio/PitchDetector.h"
#include "gc/studio/RigSettings.h"
#include "gc/studio/TakeAlignment.h"
#include "gc/studio/TakeRecorder.h"

#include <juce_core/juce_core.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gc::app
{
/** An input device the guitar can be plugged into (name as the audio host reports it). */
struct StudioInputDevice
{
    std::string name;
    int inputChannels = 0;

    friend bool operator== (const StudioInputDevice&, const StudioInputDevice&) = default;
};

/** An effect plug-in the rig can insert. */
struct StudioPlugin
{
    PluginReference reference;
    std::string name;
    std::string manufacturer;

    friend bool operator== (const StudioPlugin&, const StudioPlugin&) = default;
};

/** What the studio needs from the audio device and plug-in hosting. gc_core
    cannot include the hosting library, so the app implements this on top of
    hosting::AudioHost and hosting::PluginCatalog (gc::gui::HostStudioAudio);
    tests use a fake. Message thread, except scanPlugins(). */
class StudioAudio
{
public:
    virtual ~StudioAudio() = default;

    /** Devices with at least one input channel. */
    virtual std::vector<StudioInputDevice> inputDevices() = 0;
    /** The input used when RigSettings::inputDeviceName is empty. */
    virtual std::string defaultInputName() = 0;
    /** Effects, input device, channel and buffer size. */
    virtual void apply (const RigSettings& settings) = 0;
    /** A guitar input for InputSession; its start() throws when the input cannot open. */
    virtual std::shared_ptr<studio::SessionInput> makeInput() = 0;
    /** Swift GuitarRig.monitoringLatency (seconds). */
    virtual double monitoringLatency() = 0;
    /** The tuner analysis of the dry input since the last call. */
    virtual std::vector<studio::TunerStream::Update> pollTuner() = 0;

    /** Rate of the capture clock (the device), 0 when no device is open. */
    virtual double captureSampleRate() = 0;
    /** Alignment of a take starting now; nullopt while the player is stopped. */
    virtual std::optional<studio::TakeAlignment> takeAlignment (double userCorrectionSeconds) = 0;
    virtual void attachRecorder (std::shared_ptr<studio::TakeRecorder> recorder) = 0;
    /** Returns once the audio thread no longer uses the attached recorder. */
    virtual void detachRecorder() = 0;

    /** Known effect plug-ins, sorted by name. */
    virtual std::vector<StudioPlugin> plugins() = 0;
    /** Background thread: scans for plug-ins (out of process) and saves the list. */
    virtual void scanPlugins() = 0;
    /** Inserts the plug-in after the built-in effects; nullopt removes it.
        @throws std::runtime_error when it cannot be loaded (the previous one stays). */
    virtual void loadPlugin (const std::optional<PluginReference>& reference) = 0;
    /** Whether a plug-in is inserted (its editor can be shown). */
    virtual bool hasPlugin() = 0;
};

/** Port of the Swift `StudioModel`: guitar input, tuner, effects, take
    recording and practice statistics. Audio rules live in gc::studio; this wires
    them to the app. Implements AppController's StudioHooks (call
    `app.setStudio (&studio)`; the constructor does it, the destructor undoes it).

    Takes (ARCHITECTURE decision 22, capture-clock form): recording reads the
    StudioAudio::takeAlignment with RigSettings::latencyNudgeMS / 1000 as the
    user correction, feeds a TakeRecorder, and on stop renders it in the
    background with TakeRenderer at the practice speed and pitch onto the stems'
    length and rate, then appends the take to the song.

    Message thread only; listeners are called there. Settings persist in the
    SettingsStore (`rigSettings`, `tunerReference`, plan §4.7). */
class StudioController final : public StudioHooks, private AppController::Listener
{
public:
    class Listener
    {
    public:
        virtual ~Listener() = default;
        virtual void studioChanged() = 0;
    };

    struct Options
    {
        /** Asks for microphone access and answers (possibly later, on the
            message thread). Default: granted at once. */
        std::function<void (std::function<void (bool granted)>)> requestMicrophone;
        /** Clock for practice sessions (default Date::now). */
        std::function<Date()> now;
        /** Where raw recordings are written before rendering (default: the system temp folder). */
        juce::File temporaryDirectory;
    };

    /** @param settings may be nullptr (nothing persisted). The app, audio,
        settings and executor must outlive the controller. */
    StudioController (AppController& app, StudioAudio& audio, persist::SettingsStore* settings, Executor& executor,
                      Options options = {});
    ~StudioController() override;

    StudioController (const StudioController&) = delete;
    StudioController& operator= (const StudioController&) = delete;

    void addListener (Listener* listener);
    void removeListener (Listener* listener);

    // MARK: Input and effects

    const RigSettings& settings() const { return rigSettings; }
    /** Applies and saves new effect settings (device fields: use the setters below). */
    void setSettings (const RigSettings& settings);
    void applyTone (RigSettings::Preset preset);
    /** Device changes end a take and restart a manually enabled input. Empty = default input. */
    void setInputDevice (const std::string& name);
    void setInputChannel (int channel);
    void setBufferFrames (int frames);

    bool isInputOn() const override { return input.input() != nullptr; }
    void setInput (bool on) override;
    /** Device changes end a take. Only a manually enabled input restarts. */
    void restartInput();

    void refreshDevices();
    const std::vector<StudioInputDevice>& inputDevices() const { return devices; }
    /** Channel labels of the chosen (or default) input: "Input 1" … (at least one). */
    std::vector<std::string> channelLabels() const;
    const std::vector<StudioPlugin>& plugins() const { return pluginList; }
    double latency() const { return monitoringLatency; }

    /** Saves the plug-in choice and loads it into the rig (now when the input is on). */
    void loadPlugin (const std::optional<PluginReference>& reference);
    bool hasPlugin() const { return loadedPlugin.has_value(); }
    /** Display name "<manufacturer> – <name>" of the chosen plug-in. */
    std::optional<std::string> pluginName() const;
    void scanPlugins();
    bool isScanningPlugins() const { return scanning; }

    // MARK: Tuner

    /** Call from the UI timer: takes the tuner analysis that arrived. */
    void poll();
    const std::optional<studio::TunerReading>& tuning() const { return reading; }
    float inputPeak() const { return peak; }
    bool isClipping() const { return clipping; }
    double reference() const { return tunerReference; }
    void setReference (double hertz);

    // MARK: Recording (StudioHooks)

    bool isRecording() const override { return recording != nullptr || input.isOpeningForTake(); }
    bool isProcessingTake() const override { return processingTake; }
    /** Why a take cannot start now (translated), or nullopt. */
    std::optional<std::string> recordingBlockReason() const override;
    bool isRecordingBlocked() const override { return recordingBlockReason().has_value(); }
    void toggleRecording() override;
    /** Ends the take; called on any transport change that would break its alignment. */
    void stopRecording() override;
    /** Debug automation (Swift `debugRecordSynthetic`): records `seconds` of a
        48 kHz capture without a device, silent except a 50 ms 440 Hz burst at
        `burstAt` seconds, through the real alignment and rendering path. The
        take starts at the player's current song time (playback starts if
        needed) and is saved like a recorded one (isProcessingTake() until
        then). Returns the song time (s) at the take's start, or nullopt when a
        take cannot start now. */
    std::optional<double> recordSyntheticTake (double seconds, double burstAt);

    // MARK: Statistics (StudioHooks)

    const PracticeStats& stats() const { return practiceStats; }
    void playbackStarted (const Uuid& songID) override;
    void playbackStopped() override;
    void finishSession() override;
    void refreshStats() override;

private:
    struct Recording;
    using Alive = std::shared_ptr<int>;

    void changed();
    /** The loaded song and the loop decide whether recording is possible. */
    void appControllerChanged() override { changed(); }
    void openInput (studio::InputSession::Purpose purpose,
                    std::function<void (std::shared_ptr<studio::SessionInput>)> then);
    void startRecording (const Uuid& songID);
    void endTakeInput();
    void resetInputDisplay();
    void ensurePlugin();
    void record (const PracticeSession& session);
    void persistSettings();
    void changeDevice (const std::function<void (RigSettings&)>& change);
    Date now() const;

    AppController& app;
    StudioAudio& audio;
    persist::SettingsStore* store;
    Executor& executor;
    Options config;
    juce::ListenerList<Listener> listeners;
    Alive alive = std::make_shared<int> (0);

    RigSettings rigSettings;
    studio::InputSession input;
    std::vector<StudioInputDevice> devices;
    std::vector<StudioPlugin> pluginList;
    /** The plug-in in the rig's slot. */
    std::optional<PluginReference> loadedPlugin;
    double monitoringLatency = 0;
    bool scanning = false;

    std::optional<studio::TunerReading> reading;
    float peak = 0;
    bool clipping = false;
    double tunerReference = studio::TunerReading::defaultReference;

    std::shared_ptr<Recording> recording;
    bool processingTake = false;

    PracticeTracker tracker;
    PracticeStats practiceStats { {}, Date::now() };
};
} // namespace gc::app
