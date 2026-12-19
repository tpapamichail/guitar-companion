#include "gc/gui/MainWindow.h"

#include "gc/gui/CommandRegistry.h"
#include "gc/gui/MainComponent.h"
#include "gc/gui/Theme.h"

namespace gc::gui
{
MainWindow::MainWindow (CommandRegistry& registry, std::function<void()> onClose)
    : DocumentWindow ("Guitar Companion",
                      juce::LookAndFeel::getDefaultLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId),
                      DocumentWindow::allButtons),
      commands (registry),
      onCloseRequested (std::move (onClose))
{
    setUsingNativeTitleBar (true);

    auto* main = new MainComponent();
    main->onImportAudio = [this] { commands.commandManager().invokeDirectly (importAudio, true); };
    main->onImportFromWeb = [this] { commands.commandManager().invokeDirectly (importFromWeb, true); };
    setContentOwned (main, true);

#if ! JUCE_MAC
    setMenuBar (&commands.menuBar());
#endif
    commands.attachTo (*this);
    gc::Localization::shared().addListener (this);

    setResizable (true, true);
    setResizeLimits (800, 520, 10000, 10000);
    centreWithSize (getWidth(), getHeight());
    lookAndFeelChanged();
}

MainWindow::~MainWindow()
{
    gc::Localization::shared().removeListener (this);
    commands.detachFrom (*this);
#if ! JUCE_MAC
    setMenuBar (nullptr);
#endif
}

void MainWindow::closeButtonPressed()
{
    if (onCloseRequested)
        onCloseRequested();
}

void MainWindow::lookAndFeelChanged()
{
    DocumentWindow::lookAndFeelChanged();
    setBackgroundColour (Theme::colour (*this, windowBackgroundColourId));
}

void MainWindow::languageChanged()
{
    // Menu titles and item names come from the command registry, which
    // refreshes itself; the window title is the product name.
    repaint();
}
} // namespace gc::gui
