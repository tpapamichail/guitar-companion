#include "gc/gui/GuitarCompanionApplication.h"

#include "gc/app/AppController.h"
#include "gc/gui/AppControllerCommands.h"
#include "gc/gui/AppWiring.h"
#include "gc/gui/CommandRegistry.h"
#include "gc/gui/DebugFlags.h"
#include "gc/gui/DebugWalkthrough.h"
#include "gc/gui/MainWindow.h"
#include "gc/gui/SettingsWindow.h"
#include "gc/gui/Theme.h"
#include "gc/gui/library/RootComponent.h"
#include "gc/hosting/AudioHost.h"
#include "gc/hosting/PluginScanProcess.h"
#include "gc/import/AudioImporter.h"
#include "gc/library/AppPaths.h"
#include "gc/persist/AppearanceSettings.h"
#include "gc/persist/LanguageSettings.h"
#include "gc/persist/SettingsStore.h"

#include <GcBinaryData.h>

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

constexpr const char* audioDeviceKey = "audioDevice";
} // namespace

struct GuitarCompanionApplication::State
{
    DebugFlags flags;
    std::unique_ptr<gc::AppPaths> paths;
    std::unique_ptr<gc::persist::SettingsStore> settings;
    std::unique_ptr<gc::persist::LanguageSettings> language;
    std::unique_ptr<ThemeController> theme;
    std::unique_ptr<gc::persist::AppearanceSettings> appearance;

    // Engine first, audio host after it (destroyed before it), controller last.
    std::unique_ptr<app::ThreadPoolExecutor> executor;
    std::unique_ptr<audio::PlaybackEngine> engine;
    std::unique_ptr<hosting::AudioHost> audioHost;
    std::unique_ptr<AudioHostOutput> audioOutput;
    std::unique_ptr<app::AppController> controller;

    std::unique_ptr<AppControllerCommands> handler;
    std::unique_ptr<CommandRegistry> commands;
    std::unique_ptr<NativeDialogs> dialogs;
    RootComponent* root = nullptr; // owned by the main window
    std::unique_ptr<MainWindow> mainWindow;
    std::unique_ptr<SettingsWindow> settingsWindow;
    std::unique_ptr<DebugWalkthrough> walkthrough;
    UiTimer timer;
    /** The tuner readings polled from the audio host each tick (the studio, WP17, consumes them). */
    std::function<void (std::vector<studio::TunerStream::Update>)> tunerSink;
#if JUCE_MAC
    juce::PopupMenu appleMenu;
#endif

    void showSettings()
    {
        if (settingsWindow == nullptr)
            settingsWindow = std::make_unique<SettingsWindow> (*language, *appearance, [this] {
                juce::MessageManager::callAsync ([this] { settingsWindow.reset(); });
            });
        settingsWindow->setVisible (true);
        settingsWindow->toFront (true);
    }

    /** Where the other packages' views plug in (see ViewSlots). Empty
        factories show placeholders. */
    ViewSlots makeViewSlots()
    {
        ViewSlots slots;
        // WP15: slots.practice, slots.mixer, slots.transportBar
        // WP16: slots.practiceDisplay, slots.statistics, slots.lyricsEditor
        // WP17: slots.takes, slots.showGuitarWindow (and a richer settings window)
        slots.showSettings = [this] { showSettings(); };
        return slots;
    }

    void tick()
    {
        controller->dispatchNotifications(); // also delivers the engine's end-of-song notification
        auto updates = audioHost->pollTuner();
        if (tunerSink && ! updates.empty())
            tunerSink (std::move (updates));
    }

    void saveAudioDevice()
    {
        if (audioHost == nullptr || settings == nullptr)
            return;
        try
        {
            const auto xml = audioHost->stateXml();
            if (xml.isEmpty())
                settings->remove (audioDeviceKey);
            else
                settings->set (audioDeviceKey, xml.toStdString());
        }
        catch (const std::exception& error)
        {
            DBG ("Cannot save the audio device: " << error.what());
        }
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
    auto& strings = gc::Localization::shared();
    loadBundledTranslations (strings);
    s.language = std::make_unique<gc::persist::LanguageSettings> (*s.settings, strings,
                                                                  juce::SystemStats::getDisplayLanguage());
    if (s.flags.language)
        strings.setLanguage (*s.flags.language); // this run only, like -appLanguage in the Swift app

    s.theme = std::make_unique<ThemeController>();
    s.appearance = std::make_unique<gc::persist::AppearanceSettings> (
        *s.settings, [theme = s.theme.get()] (AppearanceMode mode) { theme->apply (mode); });

    // Playback and the audio device.
    s.executor = std::make_unique<app::ThreadPoolExecutor>();
    s.engine = std::make_unique<audio::PlaybackEngine>();
    s.audioHost = std::make_unique<hosting::AudioHost> (*s.engine);
    if (const auto error = s.audioHost->open (s.settings->getString (audioDeviceKey).value_or (juce::String())); error.isNotEmpty())
        DBG ("Audio device: " << error);
    s.audioOutput = std::make_unique<AudioHostOutput> (*s.audioHost);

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
    s.controller->setAudioOutput (s.audioOutput.get());
    s.controller->onReveal = [] (const juce::File& file) { file.revealToUser(); };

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

#if JUCE_MAC
    s.appleMenu.addCommandItem (&s.commands->commandManager(), showSettings);
    juce::MenuBarModel::setMacMainMenu (&s.commands->menuBar(), &s.appleMenu);
#endif

    s.dialogs = std::make_unique<NativeDialogs> (AudioImporter::supportedExtensions());
    auto root = std::make_unique<RootComponent> (*s.controller, *s.dialogs, s.makeViewSlots());
    s.root = root.get();
    s.mainWindow = std::make_unique<MainWindow> (*s.commands, std::move (root), [] { quit(); });
    s.mainWindow->setVisible (true);

    s.timer.tick = [this] { state->tick(); };
    s.timer.startTimerHz (30);

#if GC_DEBUG_AUTOMATION
    if (s.flags.snapshotDir || s.flags.importAudio)
        s.walkthrough = std::make_unique<DebugWalkthrough> (*s.controller, *s.theme, *s.mainWindow, s.flags, [] { quit(); });
#endif
}

void GuitarCompanionApplication::shutdown()
{
    if (state == nullptr)
        return;
    auto& s = *state;
    s.timer.stopTimer();
    s.walkthrough.reset();
#if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (nullptr);
#endif
    s.settingsWindow.reset();
    s.mainWindow.reset();
    s.root = nullptr;
    s.commands.reset();
    s.handler.reset();
    if (s.controller != nullptr)
        s.controller->setAudioOutput (nullptr);
    s.controller.reset(); // cancels running work and waits for it
    s.saveAudioDevice();
    s.audioOutput.reset();
    if (s.audioHost != nullptr)
        s.audioHost->close();
    s.audioHost.reset();
    s.engine.reset();
    s.executor.reset();
    state.reset();
}

void GuitarCompanionApplication::systemRequestedQuit() { quit(); }
} // namespace gc::gui
