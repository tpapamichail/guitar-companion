// Guitar Companion (JUCE port) entry point. Everything except the
// JUCEApplication glue lives in gc_ui.
#include <juce_gui_basics/juce_gui_basics.h>

#include "gc/gui/MainWindow.h"

namespace
{
class GuitarCompanionApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise (const juce::String&) override
    {
        mainWindow = std::make_unique<gc::gui::MainWindow> ([] { quit(); });
        mainWindow->setVisible (true);
    }

    void shutdown() override { mainWindow.reset(); }

    void systemRequestedQuit() override { quit(); }

private:
    std::unique_ptr<gc::gui::MainWindow> mainWindow;
};
} // namespace

START_JUCE_APPLICATION (GuitarCompanionApplication)
