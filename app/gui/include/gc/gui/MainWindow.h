#pragma once

#include "gc/support/Localization.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace gc::gui
{
class CommandRegistry;

/** The main application window: owns a MainComponent, routes keys through
    the command shortcuts and shows the menu bar inside the window on Windows
    and Linux (macOS uses the global menu bar). */
class MainWindow final : public juce::DocumentWindow, private gc::Localization::Listener
{
public:
    /** @param onCloseRequested called when the user presses the close button. */
    MainWindow (CommandRegistry& commands, std::function<void()> onCloseRequested);
    ~MainWindow() override;

    void closeButtonPressed() override;
    void lookAndFeelChanged() override;

private:
    void languageChanged() override;

    CommandRegistry& commands;
    std::function<void()> onCloseRequested;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
};
} // namespace gc::gui
