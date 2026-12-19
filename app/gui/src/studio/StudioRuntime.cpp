#include "gc/gui/studio/StudioRuntime.h"

namespace gc::gui
{
namespace
{
constexpr int tunerHz = 30;
constexpr const char* deviceKey = "audioDevice";
} // namespace

StudioRuntime::StudioRuntime (app::AppController& appController, persist::SettingsStore& settingsStore,
                              app::Executor& executor, CommandRegistry* commandRegistry, StudioRuntimeOptions options)
    : app (appController), settings (settingsStore), commands (commandRegistry)
{
    // The host renders the app's engine: created after it, destroyed before it (in ~StudioRuntime).
    host = std::make_unique<hosting::AudioHost> (app.engine(), std::move (options.deviceTypes));
    const auto cache = options.pluginCache != juce::File() ? options.pluginCache
                                                           : app.paths().root().getChildFile ("plugins.xml");
    catalog = std::make_unique<hosting::PluginCatalog> (cache, options.pluginScanner);
    audio = std::make_unique<HostStudioAudio> (*host, *catalog);
    audio->beforePluginChange = [this] { closePluginEditor(); };

    openError = host->open (settings.getString (deviceKey).value_or (juce::String()));
    if (app.loadedSongID())
        audio->songLoaded (app.engine().sampleRate());
    host->deviceManager().addChangeListener (this);
    app.setAudioOutput (audio.get());

    controller = std::make_unique<app::StudioController> (app, *audio, &settings, executor, std::move (options.studio));
    controller->addListener (this);
    lastRecording = controller->isRecording();
    lastBlocked = controller->isRecordingBlocked();
    app.addListener (this);
    updateGuitarWindow();
    startTimerHz (tunerHz);
}

StudioRuntime::~StudioRuntime()
{
    stopTimer();
    app.removeListener (this);
    guitar.reset();
    closePluginEditor();
    controller->removeListener (this);
    controller.reset(); // ends a take, closes the input, leaves the app's studio hooks
    app.setAudioOutput (nullptr);
    host->deviceManager().removeChangeListener (this);
    saveDeviceState();
    host->close();
    audio.reset();
    catalog.reset();
    host.reset();
}

void StudioRuntime::saveDeviceState()
{
    try
    {
        const auto state = host->stateXml();
        if (state.isEmpty())
            settings.remove (deviceKey);
        else if (settings.getString (deviceKey) != std::optional<juce::String> (state))
            settings.set (deviceKey, state.toStdString());
    }
    catch (const std::exception&)
    {
        // Not fatal: the device opens with the defaults next time.
    }
}

void StudioRuntime::changeListenerCallback (juce::ChangeBroadcaster*) { saveDeviceState(); }

void StudioRuntime::tick() { controller->poll(); }

void StudioRuntime::appControllerChanged() { updateGuitarWindow(); }

void StudioRuntime::studioChanged()
{
    const bool recording = controller->isRecording(), blocked = controller->isRecordingBlocked();
    if (recording == lastRecording && blocked == lastBlocked)
        return;
    lastRecording = recording;
    lastBlocked = blocked;
    if (commands != nullptr)
        commands->stateChanged(); // Record ↔ Stop Recording in the Playback menu
}

void StudioRuntime::updateGuitarWindow()
{
    if (! app.showGuitarPanel())
    {
        guitar.reset();
        return;
    }
    if (guitar == nullptr)
    {
        guitar = std::make_unique<GuitarWindow> (*controller, [this] {
            // Closing the window clears the flag; the listener then drops the window.
            app.setShowGuitarPanel (false);
        });
        guitar->panel().onShowPluginEditor = [this] { showPluginEditor(); };
        if (commands != nullptr)
            commands->attachTo (*guitar); // playback shortcuts work in the guitar window too
    }
    guitar->setVisible (true);
}

void StudioRuntime::showGuitarWindow()
{
    if (! app.showGuitarPanel())
        app.setShowGuitarPanel (true); // the listener opens the window
    updateGuitarWindow();
    if (guitar != nullptr)
        guitar->toFront (true);
}

void StudioRuntime::showPluginEditor()
{
    auto* instance = audio->pluginInstance();
    if (instance == nullptr)
        return;
    if (pluginEditor == nullptr)
        pluginEditor = std::make_unique<PluginEditorWindow> (*instance, [this] {
            juce::MessageManager::callAsync ([safe = juce::WeakReference<StudioRuntime> (this)] {
                if (safe != nullptr)
                    safe->closePluginEditor();
            });
        });
    pluginEditor->setVisible (true);
    pluginEditor->toFront (true);
}

void StudioRuntime::closePluginEditor() { pluginEditor.reset(); }
} // namespace gc::gui
