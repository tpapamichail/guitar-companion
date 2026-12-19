#include "gc/app/StudioController.h"

#include "gc/studio/TakeError.h"
#include "gc/studio/TakeRenderer.h"
#include "gc/support/Localization.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <stdexcept>

namespace gc::app
{
namespace
{
/** Readings below this periodicity are noise, not a string (Swift StudioModel). */
constexpr double minimumClarity = 0.85;

std::string text (const juce::String& s) { return s.toStdString(); }
} // namespace

/** A take being recorded: everything needed to place it once it stops. */
struct StudioController::Recording
{
    Uuid songID;
    std::shared_ptr<studio::TakeRecorder> recorder;
    juce::File raw;
    studio::TakeAlignment alignment;
    double pitch = 0;
    juce::int64 stemFrames = 0;
    double stemSampleRate = 0;
};

StudioController::StudioController (AppController& appController, StudioAudio& studioAudio,
                                    persist::SettingsStore* settingsStore, Executor& work, Options options)
    : app (appController), audio (studioAudio), store (settingsStore), executor (work), config (std::move (options))
{
    rigSettings = RigSettings::preset (RigSettings::Preset::clean);
    if (store != nullptr)
    {
        if (auto stored = store->get ("rigSettings"))
        {
            try
            {
                rigSettings = decodeRigSettings (*stored);
            }
            catch (const std::exception&)
            {
                // Unreadable settings fall back to the Clean preset, like the Swift app.
            }
        }
        if (auto reference = store->getDouble ("tunerReference"))
            tunerReference = studio::TunerReading::clampReference (*reference);
    }
    audio.apply (rigSettings);
    practiceStats = PracticeStats ({}, now());
    app.setStudio (this);
    app.addListener (this);
}

StudioController::~StudioController()
{
    app.removeListener (this);
    if (&app.studioHooks() == this)
        app.setStudio (nullptr);
    if (recording != nullptr)
    {
        audio.detachRecorder();
        recording->raw.deleteFile();
    }
    input.close();
    alive.reset();
    // Rendering and scanning reference the audio and the controller's alive token only.
    executor.waitForBackgroundWork();
}

void StudioController::addListener (Listener* listener) { listeners.add (listener); }
void StudioController::removeListener (Listener* listener) { listeners.remove (listener); }

void StudioController::changed()
{
    listeners.call ([] (Listener& l) { l.studioChanged(); });
}

Date StudioController::now() const { return config.now ? config.now() : Date::now(); }

// MARK: - Settings

void StudioController::persistSettings()
{
    if (store == nullptr)
        return;
    try
    {
        store->set ("rigSettings", encodeRigSettings (rigSettings));
    }
    catch (const std::exception& error)
    {
        app.showError (error);
    }
}

void StudioController::setSettings (const RigSettings& settings)
{
    rigSettings = settings;
    audio.apply (rigSettings);
    persistSettings();
    changed();
}

void StudioController::applyTone (RigSettings::Preset preset) { setSettings (rigSettings.applyingTone (preset)); }

void StudioController::changeDevice (const std::function<void (RigSettings&)>& change)
{
    // Device changes end a take; only a manually enabled input comes back.
    const bool restart = isInputOn() && input.isManual();
    if (isInputOn() || input.isOpeningForTake())
    {
        stopRecording();
        input.close();
        resetInputDisplay();
    }
    change (rigSettings);
    audio.apply (rigSettings);
    persistSettings();
    changed();
    if (restart)
        setInput (true);
}

void StudioController::setInputDevice (const std::string& name)
{
    changeDevice ([&] (RigSettings& s) {
        s.inputDeviceName = name.empty() ? std::nullopt : std::optional<std::string> (name);
    });
}

void StudioController::setInputChannel (int channel)
{
    changeDevice ([&] (RigSettings& s) { s.inputChannel = std::max (0, channel); });
}

void StudioController::setBufferFrames (int frames)
{
    changeDevice ([&] (RigSettings& s) { s.bufferFrames = frames; });
}

// MARK: - Input

void StudioController::setInput (bool on)
{
    if (on)
    {
        openInput (studio::InputSession::Purpose::manual, [] (std::shared_ptr<studio::SessionInput>) {});
        return;
    }
    stopRecording();
    input.close();
    resetInputDisplay();
    changed();
}

void StudioController::restartInput()
{
    if (! isInputOn() && ! input.isOpeningForTake())
        return;
    const bool restart = input.isManual();
    stopRecording();
    input.close();
    resetInputDisplay();
    changed();
    if (restart)
        setInput (true);
}

void StudioController::openInput (studio::InputSession::Purpose purpose,
                                  std::function<void (std::shared_ptr<studio::SessionInput>)> then)
{
    auto request = input.beginOpen (purpose);
    if (request.existing != nullptr)
    {
        then (request.existing);
        return;
    }
    if (! request.token)
    {
        then (nullptr); // another open is pending
        return;
    }
    const auto token = *request.token;
    changed(); // isRecording() covers an input opening for a take

    auto prepare = [this, token, then, weak = std::weak_ptr<int> (alive)] (bool granted) {
        if (weak.expired())
            return;
        if (! granted)
        {
            input.completeOpen (token, nullptr);
            app.showAlert ({ text (gc::tr ("Microphone Access Needed")),
                             text (gc::tr ("Allow Guitar Companion to use the microphone in System Settings → "
                                           "Privacy & Security → Microphone, then try again.")) });
            changed();
            then (nullptr);
            return;
        }
        std::shared_ptr<studio::SessionInput> opened;
        try
        {
            audio.apply (rigSettings);
            opened = input.completeOpen (token, audio.makeInput());
        }
        catch (const std::exception& error)
        {
            input.failOpen (token);
            app.showError (error);
            changed();
            then (nullptr);
            return;
        }
        if (opened != nullptr)
        {
            ensurePlugin();
            monitoringLatency = audio.monitoringLatency();
        }
        changed();
        then (opened);
    };

    if (config.requestMicrophone)
        config.requestMicrophone (std::move (prepare));
    else
        prepare (true);
}

void StudioController::resetInputDisplay()
{
    reading.reset();
    peak = 0;
    clipping = false;
    monitoringLatency = 0;
}

void StudioController::refreshDevices()
{
    devices = audio.inputDevices();
    pluginList = audio.plugins();
    changed();
}

std::vector<std::string> StudioController::channelLabels() const
{
    const auto name = rigSettings.inputDeviceName.value_or (audio.defaultInputName());
    int channels = 1;
    for (const auto& device : devices)
        if (device.name == name)
            channels = std::max (1, device.inputChannels);
    std::vector<std::string> labels;
    for (int c = 0; c < channels; ++c)
        labels.push_back (text (gc::tr ("Input {1}", juce::String (c + 1))));
    return labels;
}

// MARK: - Plug-ins

void StudioController::ensurePlugin()
{
    if (rigSettings.pluginID == loadedPlugin)
        return;
    try
    {
        audio.loadPlugin (rigSettings.pluginID);
        loadedPlugin = rigSettings.pluginID;
    }
    catch (const std::exception& error)
    {
        rigSettings.pluginID.reset();
        persistSettings();
        app.showError (error);
    }
    monitoringLatency = audio.monitoringLatency();
}

void StudioController::loadPlugin (const std::optional<PluginReference>& reference)
{
    rigSettings.pluginID = reference;
    persistSettings();
    if (isInputOn() || ! reference)
        ensurePlugin();
    changed();
}

std::optional<std::string> StudioController::pluginName() const
{
    if (! rigSettings.pluginID)
        return std::nullopt;
    for (const auto& plugin : pluginList)
        if (plugin.reference == *rigSettings.pluginID)
            return plugin.manufacturer + " \xe2\x80\x93 " + plugin.name;
    return std::nullopt;
}

void StudioController::scanPlugins()
{
    if (scanning)
        return;
    scanning = true;
    changed();
    auto* host = &audio;
    executor.background ([this, host, weak = std::weak_ptr<int> (alive)] {
        try
        {
            host->scanPlugins();
        }
        catch (const std::exception&)
        {
            // A failed scan leaves the known list as it was.
        }
        executor.post ([this, weak] {
            if (weak.expired())
                return;
            scanning = false;
            refreshDevices();
        });
    });
}

// MARK: - Tuner

void StudioController::poll()
{
    if (! isInputOn())
        return;
    auto updates = audio.pollTuner();
    if (updates.empty())
        return;
    const auto& last = updates.back();
    peak = last.peak;
    clipping = last.isClipping();
    if (last.pitch && last.pitch->clarity > minimumClarity)
        reading.emplace (last.pitch->frequency, tunerReference);
    else
        reading.reset();
    changed();
}

void StudioController::setReference (double hertz)
{
    tunerReference = studio::TunerReading::clampReference (hertz);
    if (store != nullptr)
    {
        try
        {
            store->set ("tunerReference", tunerReference);
        }
        catch (const std::exception& error)
        {
            app.showError (error);
        }
    }
    if (reading)
        reading.emplace (reading->frequency, tunerReference);
    changed();
}

// MARK: - Recording

std::optional<std::string> StudioController::recordingBlockReason() const
{
    const auto reason = gc::recordingBlockReason (app.loadedSongID().has_value(), app.loop().has_value(), processingTake);
    if (! reason)
        return std::nullopt;
    switch (*reason)
    {
        case RecordingBlock::noSong: return text (gc::tr ("Open a song with stems first."));
        case RecordingBlock::loop: return text (gc::tr ("Clear the A–B loop to record a take."));
        case RecordingBlock::saving: return text (gc::tr ("The previous take is still being saved."));
    }
    return std::nullopt;
}

void StudioController::toggleRecording()
{
    if (isRecording())
    {
        stopRecording();
        return;
    }
    if (auto reason = recordingBlockReason())
    {
        app.showAlert ({ text (gc::tr ("Cannot Record")), *reason });
        return;
    }
    const auto songID = *app.loadedSongID();
    openInput (studio::InputSession::Purpose::take, [this, songID] (std::shared_ptr<studio::SessionInput> opened) {
        if (opened == nullptr || opened != input.input())
            return;
        if (app.loadedSongID() != std::optional<Uuid> (songID) || recordingBlockReason())
        {
            endTakeInput();
            changed();
            return;
        }
        startRecording (songID);
    });
}

void StudioController::startRecording (const Uuid& songID)
{
    const auto folder = config.temporaryDirectory != juce::File()
                            ? config.temporaryDirectory
                            : juce::File::getSpecialLocation (juce::File::tempDirectory);
    folder.createDirectory();
    const auto raw = folder.getChildFile ("take-" + juce::String (Uuid::random().upperString()) + ".wav");
    try
    {
        auto recorder = std::make_shared<studio::TakeRecorder> (raw, audio.captureSampleRate());
        if (! app.isPlaying())
            app.togglePlayback();
        const auto alignment = audio.takeAlignment (rigSettings.latencyNudgeMS / 1000.0);
        if (! alignment)
            throw studio::TakeError (studio::TakeError::Kind::empty);
        auto& player = app.engine();
        auto take = std::make_shared<Recording>();
        take->songID = songID;
        take->recorder = recorder;
        take->raw = raw;
        take->alignment = *alignment;
        take->pitch = player.pitchSemitones();
        take->stemFrames = player.length();
        take->stemSampleRate = player.sampleRate();
        audio.attachRecorder (std::move (recorder));
        recording = std::move (take);
    }
    catch (const std::exception& error)
    {
        endTakeInput();
        raw.deleteFile();
        app.showError (error);
    }
    changed();
}

std::optional<double> StudioController::recordSyntheticTake (double seconds, double burstAt)
{
    const auto songID = app.loadedSongID();
    if (! songID || isRecording() || recordingBlockReason())
        return std::nullopt;
    constexpr double sampleRate = 48000;
    const auto folder = config.temporaryDirectory != juce::File()
                            ? config.temporaryDirectory
                            : juce::File::getSpecialLocation (juce::File::tempDirectory);
    folder.createDirectory();
    const auto raw = folder.getChildFile ("take-" + juce::String (Uuid::random().upperString()) + ".wav");
    const auto total = static_cast<int> (seconds * sampleRate);
    auto recorder = std::make_shared<studio::TakeRecorder> (raw, sampleRate, total + 1024);
    if (! app.isPlaying())
        app.togglePlayback();
    auto& player = app.engine();
    auto take = std::make_shared<Recording>();
    take->songID = *songID;
    take->recorder = recorder;
    take->raw = raw;
    take->alignment.sampleRate = sampleRate;
    take->alignment.songTimeAtStart = player.currentTime();
    take->alignment.rate = player.rate();
    take->pitch = player.pitchSemitones();
    take->stemFrames = player.length();
    take->stemSampleRate = player.sampleRate();

    constexpr int chunk = 1024;
    std::vector<float> samples (chunk);
    for (int start = 0; start < total; start += chunk)
    {
        const auto frames = std::min (chunk, total - start);
        for (int i = 0; i < frames; ++i)
        {
            const auto t = (start + i) / sampleRate;
            samples[static_cast<std::size_t> (i)] =
                t >= burstAt && t < burstAt + 0.05
                    ? 0.5f * static_cast<float> (std::sin (2 * juce::MathConstants<double>::pi * 440 * t))
                    : 0.0f;
        }
        const float* channels[] = { samples.data() };
        recorder->append (channels, 1, frames, start);
    }
    const auto songTimeAtStart = take->alignment.songTimeAtStart;
    recording = std::move (take);
    stopRecording();
    return songTimeAtStart;
}

void StudioController::endTakeInput()
{
    input.endTake();
    if (! isInputOn())
        resetInputDisplay();
}

void StudioController::stopRecording()
{
    if (! isRecording())
        return;
    auto take = std::exchange (recording, nullptr);
    if (take != nullptr)
        audio.detachRecorder();
    endTakeInput();
    if (take == nullptr)
    {
        changed();
        return;
    }
    const auto song = app.song (take->songID);
    if (! song)
    {
        take->raw.deleteFile();
        changed();
        return;
    }
    const auto id = Uuid::random();
    const auto destination = app.manager().newTakeFile (*song, id);
    const auto fileName = LibraryManager::relativeTakePath (id);
    const auto date = now();
    processingTake = true;
    changed();

    executor.background ([this, take, destination, id, fileName, date, weak = std::weak_ptr<int> (alive)] {
        std::optional<studio::SongRange> range;
        std::exception_ptr failure;
        try
        {
            const auto raw = take->recorder->finish();
            const auto start = take->alignment.songStart (raw.firstCaptureSample);
            range = studio::TakeRenderer::render (raw.file, start, take->alignment.rate, take->pitch, take->stemFrames,
                                                  take->stemSampleRate, destination);
        }
        catch (const studio::TakeError& error)
        {
            if (error.kind() != studio::TakeError::Kind::empty) // stopped before any audio arrived: keep nothing
                failure = std::current_exception();
        }
        catch (const std::exception&)
        {
            failure = std::current_exception();
        }
        take->raw.deleteFile();
        executor.post ([this, take, range, failure, id, fileName, date, weak] {
            if (weak.expired())
                return;
            processingTake = false;
            if (failure)
            {
                try
                {
                    std::rethrow_exception (failure);
                }
                catch (const std::exception& error)
                {
                    app.showError (error);
                }
            }
            else if (range)
            {
                if (auto current = app.song (take->songID))
                {
                    Take recorded;
                    recorded.id = id;
                    recorded.name = current->nextTakeName (text (gc::tr ("Take")));
                    recorded.fileName = fileName;
                    recorded.date = date;
                    recorded.start = range->start;
                    recorded.end = range->end;
                    recorded.rate = take->alignment.rate;
                    current->takes.push_back (recorded);
                    app.save (*current);
                    app.reloadTakes();
                }
            }
            changed();
        });
    });
}

// MARK: - Statistics

void StudioController::playbackStarted (const Uuid& songID)
{
    if (auto closed = tracker.playbackStarted (songID, now()))
        record (*closed);
}

void StudioController::playbackStopped() { tracker.playbackStopped (now()); }

void StudioController::finishSession()
{
    if (auto closed = tracker.finish (now()))
        record (*closed);
}

void StudioController::record (const PracticeSession& session)
{
    try
    {
        app.manager().store().record (session);
    }
    catch (const std::exception& error)
    {
        app.showError (error);
    }
    refreshStats();
}

void StudioController::refreshStats()
{
    std::vector<PracticeSession> sessions;
    try
    {
        sessions = app.manager().store().sessions();
    }
    catch (const std::exception&)
    {
    }
    practiceStats = PracticeStats (sessions, now());
    changed();
}
} // namespace gc::app
