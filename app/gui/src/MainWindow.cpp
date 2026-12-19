#include "gc/gui/MainWindow.h"

#include "gc/gui/MainComponent.h"

namespace gc::gui
{
MainWindow::MainWindow (std::function<void()> onClose)
    : DocumentWindow ("Guitar Companion",
                      juce::LookAndFeel::getDefaultLookAndFeel().findColour (
                          juce::ResizableWindow::backgroundColourId),
                      DocumentWindow::allButtons),
      onCloseRequested (std::move (onClose))
{
    setUsingNativeTitleBar (true);
    setContentOwned (new MainComponent(), true);
    setResizable (true, true);
    setResizeLimits (800, 520, 10000, 10000);
    centreWithSize (getWidth(), getHeight());
}

void MainWindow::closeButtonPressed()
{
    if (onCloseRequested)
        onCloseRequested();
}
} // namespace gc::gui
