#pragma once

#include "gc/app/AppController.h"
#include "gc/gui/CommandRegistry.h"

#include <functional>

namespace gc::gui
{
/** The menu commands and shortcuts on top of the app controller (Swift
    `AppCommands`): enablement and names from the controller's state, actions
    forwarded to it. Watches the controller and tells the registry when the
    command state changes, so menus re-enable and relabel. */
class AppControllerCommands final : public CommandHandler, private app::AppController::Listener
{
public:
    explicit AppControllerCommands (app::AppController& controller);
    ~AppControllerCommands() override;

    /** Calls `registry.stateChanged()` whenever the command state changes. */
    void attach (CommandRegistry& registry);

    /** Open the file chooser / the web address sheet / the settings window. */
    std::function<void()> onImportAudio, onImportFromWeb, onShowSettings;
    /** After Show Guitar Panel set the flag: bring the guitar window forward. */
    std::function<void()> onShowGuitarPanel;
    /** Called when `commandState()` changed (`attach` sets it). */
    std::function<void()> onCommandStateChanged;

    CommandState commandState() const override;
    void performCommand (juce::CommandID command) override;

private:
    void appControllerChanged() override;

    app::AppController& app;
    CommandState lastState;
};
} // namespace gc::gui
