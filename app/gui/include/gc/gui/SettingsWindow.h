#pragma once

#include "gc/gui/settings/SettingsComponent.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>

namespace gc::gui
{
/** A window holding a SettingsComponent (in a scroll view when it is taller
    than the screen allows). */
class SettingsWindow final : public juce::DocumentWindow, private gc::Localization::Listener
{
public:
    /** Every section the context provides (WP17: pass the app and the audio host). */
    SettingsWindow (SettingsContext context, std::function<void()> onClose);
    /** General and privacy sections only. */
    SettingsWindow (gc::persist::LanguageSettings& language,
                    gc::persist::AppearanceSettings& appearance,
                    std::function<void()> onClose);
    ~SettingsWindow() override;

    void closeButtonPressed() override;
    void lookAndFeelChanged() override;

private:
    void languageChanged() override;

    std::function<void()> onCloseRequested;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SettingsWindow)
};
} // namespace gc::gui
