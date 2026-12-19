#pragma once

#include "gc/domain/StemKind.h"
#include "gc/persist/AppearanceSettings.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

namespace gc::gui
{
class GcLookAndFeel;

using AppearanceMode = gc::persist::AppearanceSettings::Mode;

/** App-specific colours, looked up with Component::findColour so every
    component follows the active palette (set by ThemeController). */
enum ThemeColourIds : int
{
    windowBackgroundColourId = 0x6c10001,
    sidebarBackgroundColourId,
    panelBackgroundColourId,
    controlBackgroundColourId,
    primaryTextColourId,
    secondaryTextColourId,
    separatorColourId,
    accentColourId,
    inkColourId, ///< high-contrast accent for text (chord names)
    onAccentTextColourId
};

/** One appearance's colours (from Views/Theme.swift and the macOS system colours). */
struct Palette
{
    bool isDark = false;
    juce::Colour window, sidebar, panel, control, text, secondaryText, separator, accent, ink, onAccent;

    static Palette light();
    static Palette dark();
};

namespace Theme
{
    /** Refined teal accent, readable on graphite and on light surfaces. */
    juce::Colour accent();
    /** Corner radius of panels and cards. */
    inline constexpr float corner = 10.0f;
    juce::Colour stemColour (StemKind stem);
    /** Whether `mode` shows the dark palette when the OS is (not) in dark mode. */
    bool resolvesToDark (AppearanceMode mode, bool systemIsDark);
} // namespace Theme

/** Owns the app's LookAndFeel and switches it between light and dark
    (`NSAppearance` in the Swift app). In `system` mode it follows OS changes. */
class ThemeController final : private juce::DarkModeSettingListener
{
public:
    /** @param systemIsDark OS query (default: Desktop::isDarkModeActive()); injectable for tests.
        @param makeDefault  install the LookAndFeel as the default for every component. */
    explicit ThemeController (std::function<bool()> systemIsDark = {}, bool makeDefault = true);
    ~ThemeController() override;

    void apply (AppearanceMode mode);
    AppearanceMode mode() const { return currentMode; }
    bool isDark() const;
    const Palette& palette() const;

    GcLookAndFeel& lookAndFeel() { return *laf; }

    /** Re-evaluates the OS setting (called by JUCE when it changes). */
    void darkModeSettingChanged() override;

private:
    void refresh();

    std::function<bool()> systemIsDark;
    std::unique_ptr<GcLookAndFeel> laf;
    AppearanceMode currentMode = AppearanceMode::system;
    bool installedAsDefault = false;

    JUCE_DECLARE_NON_COPYABLE (ThemeController)
};
} // namespace gc::gui
