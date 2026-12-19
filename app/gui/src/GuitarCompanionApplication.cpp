#include "gc/gui/GuitarCompanionApplication.h"

#include "gc/gui/CommandRegistry.h"
#include "gc/gui/DebugFlags.h"
#include "gc/gui/MainWindow.h"
#include "gc/gui/SettingsWindow.h"
#include "gc/gui/Snapshot.h"
#include "gc/gui/Theme.h"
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
/** Until the AppController (WP13) exists the shell has no song: playback
    commands stay disabled and only the window commands act. */
class ShellCommands final : public CommandHandler
{
public:
    std::function<void (juce::CommandID)> onCommand;

    CommandState commandState() const override { return {}; }
    void performCommand (juce::CommandID id) override
    {
        if (onCommand)
            onCommand (id);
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
    ShellCommands handler;
    std::unique_ptr<CommandRegistry> commands;
    std::unique_ptr<MainWindow> mainWindow;
    std::unique_ptr<SettingsWindow> settingsWindow;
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
};

GuitarCompanionApplication::GuitarCompanionApplication() = default;
GuitarCompanionApplication::~GuitarCompanionApplication() = default;

const juce::String GuitarCompanionApplication::getApplicationName() { return "Guitar Companion"; }
const juce::String GuitarCompanionApplication::getApplicationVersion() { return GC_APP_VERSION; }

void GuitarCompanionApplication::initialise (const juce::String&)
{
    state = std::make_unique<State>();
    auto& s = *state;
    s.flags = DebugFlags::parse (getCommandLineParameterArray());

    try
    {
        s.paths = std::make_unique<gc::AppPaths> (s.flags.root ? gc::AppPaths (*s.flags.root) : gc::AppPaths::standard());
        s.paths->createDirectories();
    }
    catch (const std::exception& error)
    {
        juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                     getApplicationName(),
                                                     juce::String::fromUTF8 (error.what()),
                                                     nullptr,
                                                     juce::ModalCallbackFunction::create ([] (int) { quit(); }));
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

    s.handler.onCommand = [this] (juce::CommandID id) {
        if (id == showSettings)
            state->showSettings();
        // Import, playback and panels arrive with WP13/WP14/WP17.
    };
    s.commands = std::make_unique<CommandRegistry> (s.handler);

#if JUCE_MAC
    s.appleMenu.addCommandItem (&s.commands->commandManager(), showSettings);
    juce::MenuBarModel::setMacMainMenu (&s.commands->menuBar(), &s.appleMenu);
#endif

    s.mainWindow = std::make_unique<MainWindow> (*s.commands, [] { quit(); });
    s.mainWindow->setVisible (true);

#if GC_DEBUG_AUTOMATION
    if (s.flags.snapshotDir)
    {
        // The first walkthrough snapshot; WP19 continues from here.
        juce::Timer::callAfterDelay (1000, [this] {
            if (state == nullptr || state->mainWindow == nullptr)
                return;
            writeThemedSnapshots (*state->mainWindow, *state->theme, *state->flags.snapshotDir, "0-empty");
            if (! state->flags.importAudio)
                quit();
        });
    }
#endif
}

void GuitarCompanionApplication::shutdown()
{
    if (state == nullptr)
        return;
#if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (nullptr);
#endif
    state->settingsWindow.reset();
    state->mainWindow.reset();
    state->commands.reset();
    state.reset();
}

void GuitarCompanionApplication::systemRequestedQuit() { quit(); }
} // namespace gc::gui
