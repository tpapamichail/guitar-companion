#pragma once

#include "gc/app/AppController.h"
#include "gc/app/StudioController.h"
#include "gc/gui/CommandRegistry.h"
#include "gc/gui/studio/HostStudioAudio.h"
#include "gc/gui/studio/StudioWindows.h"
#include "gc/hosting/AudioHost.h"
#include "gc/hosting/PluginCatalog.h"
#include "gc/persist/SettingsStore.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

namespace gc::gui
{
struct StudioRuntimeOptions
{
    /** Audio device types; empty = the platform's (tests pass the manual test device). */
    std::vector<std::unique_ptr<juce::AudioIODeviceType>> deviceTypes;
    /** Plug-in list cache; default `<library root>/plugins.xml`. */
    juce::File pluginCache;
    /** The program that scans plug-ins (`--gc-scan-plugin`); default this executable. */
    juce::File pluginScanner;
    app::StudioController::Options studio;
};

/** The guitar studio wired into the app — the one object the app shell creates
    for WP17:

        // after the AppController (and its PlaybackEngine), before any window:
        studio = std::make_unique<StudioRuntime> (app, settings, executor, &commands);
        // shutdown: destroy it before the AppController and the engine.

    It owns the audio host (opened from the `audioDevice` setting, saved back on
    changes), the plug-in catalog, the StudioController (set as the app's
    StudioHooks) and the host's AudioOutput (set on the app: the device follows
    the loaded song's rate). It shows the guitar window whenever
    `app.showGuitarPanel()` is true (closing it clears the flag), owns the
    plug-in editor window, polls the tuner from a 30 Hz timer and tells the
    command registry when the recording state changes. Message thread only. */
class StudioRuntime final : private app::AppController::Listener,
                            private app::StudioController::Listener,
                            private juce::ChangeListener,
                            private juce::Timer
{
public:
    StudioRuntime (app::AppController& app, persist::SettingsStore& settings, app::Executor& executor,
                   CommandRegistry* commands = nullptr, StudioRuntimeOptions options = {});
    ~StudioRuntime() override;

    app::StudioController& studio() { return *controller; }
    hosting::AudioHost& audioHost() { return *host; }
    hosting::PluginCatalog& pluginCatalog() { return *catalog; }
    HostStudioAudio& studioAudio() { return *audio; }
    /** Error from opening the audio device (empty when it opened). */
    const juce::String& deviceError() const { return openError; }

    /** Sets the app's guitar panel flag and brings the guitar window to the front. */
    void showGuitarWindow();
    /** The guitar window, or nullptr while it is hidden. */
    GuitarWindow* guitarWindow() const { return guitar.get(); }
    /** Opens the inserted plug-in's editor (no-op without a plug-in). */
    void showPluginEditor();
    PluginEditorWindow* pluginEditorWindow() const { return pluginEditor.get(); }
    void closePluginEditor();

    /** Writes the device state to the `audioDevice` setting (also done on every device change). */
    void saveDeviceState();
    /** The timer's work: tuner analysis. */
    void tick();

private:
    void appControllerChanged() override;
    void studioChanged() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override { tick(); }
    void updateGuitarWindow();

    app::AppController& app;
    persist::SettingsStore& settings;
    CommandRegistry* commands;
    juce::String openError;
    std::unique_ptr<hosting::AudioHost> host;
    std::unique_ptr<hosting::PluginCatalog> catalog;
    std::unique_ptr<HostStudioAudio> audio;
    std::unique_ptr<app::StudioController> controller;
    std::unique_ptr<GuitarWindow> guitar;
    std::unique_ptr<PluginEditorWindow> pluginEditor;
    bool lastRecording = false, lastBlocked = true;

    JUCE_DECLARE_WEAK_REFERENCEABLE (StudioRuntime)
};
} // namespace gc::gui
