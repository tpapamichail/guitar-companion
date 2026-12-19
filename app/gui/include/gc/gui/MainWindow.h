#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace gc::gui
{
/** The main application window; owns a MainComponent. */
class MainWindow final : public juce::DocumentWindow
{
public:
    /** @param onCloseRequested called when the user presses the close button. */
    explicit MainWindow (std::function<void()> onCloseRequested);

    void closeButtonPressed() override;

private:
    std::function<void()> onCloseRequested;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
};
} // namespace gc::gui
