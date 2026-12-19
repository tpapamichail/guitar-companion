#include "gc/gui/MainWindow.h"

#include "gc/gui/CommandRegistry.h"
#include "gc/gui/Theme.h"
#include "gc/gui/platform/WindowChrome.h"

namespace gc::gui
{
MainWindow::MainWindow (CommandRegistry& registry, std::unique_ptr<juce::Component> content, std::function<void()> onClose)
    : DocumentWindow ("Guitar Companion",
                      juce::LookAndFeel::getDefaultLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId),
                      DocumentWindow::allButtons),
      commands (registry),
      onCloseRequested (std::move (onClose))
{
    setUsingNativeTitleBar (true);

    setContentOwned (content.release(), true);

#if ! JUCE_MAC
    setMenuBar (&commands.menuBar());
#endif
    commands.attachTo (*this);
    gc::Localization::shared().addListener (this);

    setResizable (true, true);
    setResizeLimits (800, 520, 10000, 10000);
    centreWithSize (getWidth(), getHeight());
    lookAndFeelChanged();
    applyChrome();
}

void MainWindow::applyChrome()
{
    // macOS: the toolbar row lives in a transparent, unified title bar (the
    // Swift window's .toolbarBackground(.hidden) with a NavigationSplitView).
    if (platform::applyUnifiedTitleBar (*this, Theme::toolbarHeight))
        if (auto* content = getContentComponent())
            content->resized();
}

void MainWindow::visibilityChanged()
{
    DocumentWindow::visibilityChanged();
    if (isVisible() && ! platform::hasUnifiedTitleBar (*this))
        applyChrome();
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
