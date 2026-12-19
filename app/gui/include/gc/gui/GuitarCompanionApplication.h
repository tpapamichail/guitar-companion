#pragma once

#include "gc/support/Localization.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>

namespace gc::gui
{
/** Registers the translations embedded in the app (app/resources/i18n). */
void loadBundledTranslations (gc::Localization& localization);

/** The JUCEApplication: settings, language, theme, the app controller with
    its worker, playback engine and audio host, commands and windows.

    Plugging in the views of other packages: fill the fields of the
    `ViewSlots` built in `State::makeViewSlots` (GuitarCompanionApplication.cpp). */
class GuitarCompanionApplication final : public juce::JUCEApplication
{
public:
    GuitarCompanionApplication();
    ~GuitarCompanionApplication() override;

    const juce::String getApplicationName() override;
    const juce::String getApplicationVersion() override;
    /** Plug-in scan children and debug runs start next to a running app
        (see allowsAnotherInstance); a normal launch brings the running one forward. */
    bool moreThanOneInstanceAllowed() override;

    void initialise (const juce::String& commandLine) override;
    void shutdown() override;
    void systemRequestedQuit() override;
    void anotherInstanceStarted (const juce::String&) override {}

private:
    struct State;
    std::unique_ptr<State> state;
};
} // namespace gc::gui
