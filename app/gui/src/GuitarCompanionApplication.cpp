#include "gc/gui/GuitarCompanionApplication.h"

#include "gc/app/AppController.h"
#include "gc/app/GpuSupport.h"
#include "gc/app/WorkerCheck.h"
#include "gc/gui/AppControllerCommands.h"
#include "gc/gui/AppWiring.h"
#include "gc/gui/CommandRegistry.h"
#include "gc/gui/DebugFlags.h"
#include "gc/gui/DebugWalkthrough.h"
#include "gc/gui/MainWindow.h"
#include "gc/gui/SettingsWindow.h"
#include "gc/gui/ShortcutSelfTest.h"
#include "gc/gui/Theme.h"
#include "gc/gui/library/RootComponent.h"
#include "gc/gui/platform/LegacyPlugin.h"
#include "gc/gui/platform/MicrophonePermission.h"
#include "gc/gui/platform/SwiftPreferences.h"
#include "gc/gui/platform/WindowStateKeeper.h"
#include "gc/gui/studio/StudioRuntime.h"
#include "gc/hosting/PluginScanProcess.h"
#include "gc/import/AudioImporter.h"
#include "gc/library/AppPaths.h"
#include "gc/persist/AppearanceSettings.h"
#include "gc/persist/LanguageSettings.h"
#include "gc/persist/SettingsStore.h"

#include <GcBinaryData.h>

#include <iostream>

namespace gc::gui
{
void loadBundledTranslations (gc::Localization& localization)
{
    localization.addTranslations ("el", juce::String::fromUTF8 (gc_binary::el_txt, gc_binary::el_txtSize));
}

namespace
{
/** One UI timer for the whole app (30 Hz). */
class UiTimer final : public juce::Timer
{
public:
    std::function<void()> tick;
    void timerCallback() override
    {
        if (tick)
            tick();
    }
};
} // namespace

struct GuitarCompanionApplication::State
{
    DebugFlags flags;
    std::unique_ptr<gc::AppPaths> paths;
    std::unique_ptr<gc::persist::SettingsStore> settings;
    std::unique_ptr<gc::persist::LanguageSettings> language;
    std::unique_ptr<ThemeController> theme;
    std::unique_ptr<gc::persist::AppearanceSettings> appearance;

    // Engine first, then the controller, the commands and the studio runtime
    // (which owns the app's one AudioHost/AudioDeviceManager); destroyed in reverse.
    std::unique_ptr<app::ThreadPoolExecutor> executor;
    std::unique_ptr<audio::PlaybackEngine> engine;
    std::unique_ptr<app::AppController> controller;
    std::unique_ptr<app::GpuSupport> gpu; // "Install GPU support" (Windows/Linux packages)

    std::unique_ptr<AppControllerCommands> handler;
    std::unique_ptr<CommandRegistry> commands;
    std::unique_ptr<StudioRuntime> studio;
    std::unique_ptr<NativeDialogs> dialogs;
    RootComponent* root = nullptr; // owned by the main window
    std::unique_ptr<MainWindow> mainWindow;
    std::unique_ptr<platform::WindowStateKeeper> mainWindowState; // destroyed before the window
    std::unique_ptr<SettingsWindow> settingsWindow;
    std::unique_ptr<DebugWalkthrough> walkthrough;
    std::unique_ptr<ShortcutSelfTestRunner> shortcutTest;
    UiTimer timer;
#if JUCE_MAC
    juce::PopupMenu appleMenu;
#endif

    void showSettings()
    {
        if (settingsWindow == nullptr)
        {
            SettingsContext context { *language, *appearance, controller.get(),
                                      studio != nullptr ? &studio->audioHost() : nullptr,
                                      [] (const juce::File& file) { file.revealToUser(); }, gpu.get() };
            settingsWindow = std::make_unique<SettingsWindow> (std::move (context), [this] {
                juce::MessageManager::callAsync ([this] { settingsWindow.reset(); });
            });
        }
        settingsWindow->setVisible (true);
        settingsWindow->toFront (true);
    }

    /** Where the other packages' views plug in (see ViewSlots, makeAppViewSlots). */
    ViewSlots makeViewSlots()
    {
        return makeAppViewSlots (commands.get(), studio.get(), [this] { showSettings(); });
    }

    void tick()
    {
        // Also delivers the engine's end-of-song notification; the studio
        // runtime polls the tuner on its own timer.
        controller->dispatchNotifications();
    }
};

GuitarCompanionApplication::GuitarCompanionApplication() = default;
GuitarCompanionApplication::~GuitarCompanionApplication() = default;

const juce::String GuitarCompanionApplication::getApplicationName() { return "Guitar Companion"; }
const juce::String GuitarCompanionApplication::getApplicationVersion() { return GC_APP_VERSION; }

bool GuitarCompanionApplication::moreThanOneInstanceAllowed()
{
    return allowsAnotherInstance (getCommandLineParameterArray());
}

void GuitarCompanionApplication::initialise (const juce::String&)
{
    // A plug-in scan child does its job before anything else and quits.
    if (const auto code = hosting::PluginScanProcess::runChild (getCommandLineParameterArray()))
    {
        setApplicationReturnValue (*code);
        quit();
        return;
    }

    state = std::make_unique<State>();
    auto& s = *state;
    s.flags = DebugFlags::parse (getCommandLineParameterArray());

    const auto fail = [this] (const juce::String& message) {
        juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, getApplicationName(), message,
                                                     nullptr, juce::ModalCallbackFunction::create ([] (int) { quit(); }));
    };

    try
    {
        s.paths = std::make_unique<gc::AppPaths> (s.flags.root ? gc::AppPaths (*s.flags.root) : gc::AppPaths::standard());
        s.paths->createDirectories();
    }
    catch (const std::exception& error)
    {
        fail (juce::String::fromUTF8 (error.what()));
        return;
    }

    s.settings = std::make_unique<gc::persist::SettingsStore> (s.paths->root().getChildFile ("settings.json"));
    // First launch on macOS: take over the Swift app's preferences (read only,
    // once). Debug runs with their own root start clean.
    platform::SwiftImportResult swiftImport;
#if JUCE_MAC
    if (! s.flags.root)
    {
        try
        {
            swiftImport = platform::importSwiftPreferences (*s.settings, platform::readSwiftPreferencesDomain());
        }
        catch (const std::exception& error)
        {
            DBG ("Swift preferences import: " << error.what());
        }
    }
#endif
    auto& strings = gc::Localization::shared();
    loadBundledTranslations (strings);
    s.language = std::make_unique<gc::persist::LanguageSettings> (*s.settings, strings,
                                                                  juce::SystemStats::getDisplayLanguage());
    if (s.flags.language)
        strings.setLanguage (*s.flags.language); // this run only, like -appLanguage in the Swift app

    s.theme = std::make_unique<ThemeController>();
    s.appearance = std::make_unique<gc::persist::AppearanceSettings> (
        *s.settings, [theme = s.theme.get()] (AppearanceMode mode) { theme->apply (mode); });

    // Playback (the audio device belongs to the studio runtime below).
    s.executor = std::make_unique<app::ThreadPoolExecutor>();
    s.engine = std::make_unique<audio::PlaybackEngine>();

    // The app controller with its worker.
    try
    {
        app::AppController::Options options;
        options.workerFactory = makeWorkerFactory (*s.paths);
        options.settings = s.settings.get();
        options.appVersion = GC_APP_VERSION;
        s.controller = std::make_unique<app::AppController> (*s.paths, *s.engine, *s.executor, std::move (options));
    }
    catch (const std::exception& error)
    {
        fail (juce::String::fromUTF8 (error.what()));
        return;
    }
    s.gpu = std::make_unique<app::GpuSupport> (*s.controller, *s.executor, app::GpuSupport::Options {});
    s.controller->onReveal = [] (const juce::File& file) { file.revealToUser(); };

    // Packaged-app smoke test: no windows, wait for the worker, report, quit.
    if (const auto check = app::WorkerCheck::requested (getCommandLineParameterArray(), juce::File::getCurrentWorkingDirectory()))
    {
        s.timer.tick = [this, request = *check, started = juce::Time::getMillisecondCounterHiRes()] {
            state->controller->dispatchNotifications();
            const auto elapsed = (juce::Time::getMillisecondCounterHiRes() - started) / 1000.0;
            const auto result = app::WorkerCheck::evaluate (state->controller->workerStatus(), elapsed, 300.0);
            if (! result)
                return;
            state->timer.stopTimer();
            std::cout << "[worker-check] " << result->line << std::endl;
            if (request.report)
                request.report->replaceWithText (juce::String::fromUTF8 (result->line.c_str()) + "\n", false, false, "\n");
            setApplicationReturnValue (result->exitCode);
            quit();
        };
        s.timer.startTimerHz (10);
        return;
    }

    // Commands and windows.
    s.handler = std::make_unique<AppControllerCommands> (*s.controller);
    s.commands = std::make_unique<CommandRegistry> (*s.handler);
    s.handler->attach (*s.commands);
    s.handler->onShowSettings = [this] { state->showSettings(); };
    s.handler->onImportAudio = [this] {
        if (state->root != nullptr)
            state->root->showImportChooser();
    };
    // Import from Web: the handler presents the sheet through the controller.

    // The guitar studio: the audio host (opened from the saved device, the
    // app's audio output), plug-ins, the studio hooks and the guitar window.
    StudioRuntimeOptions studioOptions;
    studioOptions.studio.requestMicrophone = makeMicrophoneRequest (s.flags);
    s.studio = std::make_unique<StudioRuntime> (*s.controller, *s.settings, *s.executor, s.commands.get(),
                                                std::move (studioOptions));
    s.handler->onShowGuitarPanel = [this] {
        if (state->studio != nullptr)
            state->studio->showGuitarWindow();
    };
    if (swiftImport.legacyPlugin)
        platform::adoptLegacyPlugin (*swiftImport.legacyPlugin, *s.studio); // the Swift app's Audio Unit
    if (s.studio->deviceError().isNotEmpty())
        DBG ("Audio device: " << s.studio->deviceError());

#if JUCE_MAC
    s.appleMenu.addCommandItem (&s.commands->commandManager(), showSettings);
    juce::MenuBarModel::setMacMainMenu (&s.commands->menuBar(), &s.appleMenu);
#endif

    s.dialogs = std::make_unique<NativeDialogs> (AudioImporter::supportedExtensions());
    auto root = std::make_unique<RootComponent> (*s.controller, *s.dialogs, s.makeViewSlots());
    s.root = root.get();
    s.mainWindow = std::make_unique<MainWindow> (*s.commands, std::move (root), [] { quit(); });
    s.mainWindowState = std::make_unique<platform::WindowStateKeeper> (*s.mainWindow, *s.settings, "mainWindow");
    s.mainWindow->setVisible (true);

    s.timer.tick = [this] { state->tick(); };
    s.timer.startTimerHz (30);

#if GC_DEBUG_AUTOMATION
    if (s.flags.root && s.flags.shortcutTest)
    {
        // Like the Swift app: <root>/shortcuts.txt lists the failures, then quit.
        auto imports = std::make_shared<int> (0);
        s.handler->onImportAudio = [imports] { ++*imports; }; // no native chooser during the test
        ShortcutSelfTest::Environment env;
        env.clockRuns = [this] {
            return state->studio != nullptr && state->studio->audioHost().deviceManager().getCurrentAudioDevice() != nullptr;
        };
        env.settingsShown = [this] { return state->settingsWindow != nullptr && state->settingsWindow->isVisible(); };
        env.closeSettings = [this] { state->settingsWindow.reset(); };
        env.importRequests = [imports] { return *imports; };
        s.shortcutTest = std::make_unique<ShortcutSelfTestRunner> (
            std::make_unique<ShortcutSelfTest> (*s.controller, *s.mainWindow, *s.flags.shortcutTest, std::move (env)),
            s.flags.root->getChildFile ("shortcuts.txt"), [] { quit(); });
    }
    else if (s.flags.snapshotDir || s.flags.importAudio)
    {
        DebugWalkthrough::Windows windows;
        windows.guitar = [this]() -> juce::Component* {
            state->studio->showGuitarWindow();
            return state->studio->guitarWindow();
        };
        windows.closeGuitar = [this] { state->controller->setShowGuitarPanel (false); };
        windows.settings = [this]() -> juce::Component* {
            state->showSettings();
            return state->settingsWindow.get();
        };
        windows.closeSettings = [this] { state->settingsWindow.reset(); };
        windows.stats = [this]() -> const PracticeStats* { return &state->studio->studio().stats(); };
        windows.studio = [this]() -> app::StudioController* { return &state->studio->studio(); };
        s.walkthrough = std::make_unique<DebugWalkthrough> (*s.controller, *s.theme, *s.mainWindow, s.flags,
                                                            [] { quit(); }, std::move (windows));
    }
#endif
}

void GuitarCompanionApplication::shutdown()
{
    if (state == nullptr)
        return;
    auto& s = *state;
    s.timer.stopTimer();
    s.walkthrough.reset();
    s.shortcutTest.reset();
#if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (nullptr);
#endif
    s.settingsWindow.reset();
    s.mainWindowState.reset(); // saves the window's place
    s.mainWindow.reset();
    s.root = nullptr;
    s.studio.reset(); // ends a take, saves and closes the audio device, leaves the controller
    s.commands.reset();
    s.handler.reset();
    s.gpu.reset(); // cancels a running install
    s.controller.reset(); // cancels running work and waits for it
    s.engine.reset();
    s.executor.reset();
    state.reset();
}

void GuitarCompanionApplication::systemRequestedQuit() { quit(); }
} // namespace gc::gui
