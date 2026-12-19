#pragma once

#include "gc/persist/AppearanceSettings.h"
#include "gc/persist/LanguageSettings.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>

namespace gc::gui
{
/** The general section of the Swift SettingsView: app language (menu) and
    appearance (segmented). Later WPs add the AI engine and library sections.
    Changes apply immediately and relabel the window. */
class SettingsComponent final : public juce::Component, private gc::Localization::Listener
{
public:
    SettingsComponent (gc::persist::LanguageSettings& language,
                       gc::persist::AppearanceSettings& appearance,
                       gc::Localization& localization = gc::Localization::shared());
    ~SettingsComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

private:
    void languageChanged() override;
    void relabel();
    juce::String tr (const char* key) const;

    gc::persist::LanguageSettings& language;
    gc::persist::AppearanceSettings& appearance;
    gc::Localization& localization;

    juce::Label languageLabel, appearanceLabel, privacyTitle, privacyText;
    juce::ComboBox languageBox;
    std::array<juce::TextButton, 3> appearanceButtons;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SettingsComponent)
};

/** A window holding a SettingsComponent. */
class SettingsWindow final : public juce::DocumentWindow, private gc::Localization::Listener
{
public:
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
