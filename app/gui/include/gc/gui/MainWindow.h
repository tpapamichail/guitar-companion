#pragma once

#include "gc/support/Localization.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

namespace gc::gui
{
class CommandRegistry;

/** The main application window: owns its content (the library's
    RootComponent in the app), routes keys through the command shortcuts and
    shows the menu bar inside the window on Windows and Linux (macOS uses the
    global menu bar). The window takes the content's size. */
class MainWindow final : public juce::DocumentWindow, private gc::Localization::Listener
{
public:
    /** @param onCloseRequested called when the user presses the close button. */
    MainWindow (CommandRegistry& commands, std::unique_ptr<juce::Component> content, std::function<void()> onCloseRequested);
    ~MainWindow() override;

    void closeButtonPressed() override;
    void lookAndFeelChanged() override;
    void visibilityChanged() override;

private:
    void applyChrome();
    void languageChanged() override;

    CommandRegistry& commands;
    std::function<void()> onCloseRequested;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
};
} // namespace gc::gui
