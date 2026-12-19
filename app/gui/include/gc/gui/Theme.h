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
    onAccentTextColourId,
    toolbarBackgroundColourId,     ///< the unified toolbar band above the columns
    contentBackgroundColourId,     ///< the song list column (controlBackgroundColor)
    selectionColourId,             ///< focused list selection (system accent blue)
    selectionUnfocusedColourId,    ///< list selection while the list is not focused
    sidebarSelectionColourId,      ///< sidebar row selection (neutral tint)
    tertiaryTextColourId,
    controlBorderColourId,         ///< rim of bordered controls
    linkColourId                   ///< link-style buttons ("Reset")
};

/** One appearance's colours: Views/Theme.swift (accent, ink) and the macOS 27
    semantic colours the SwiftUI views show (measured in the Swift app). */
struct Palette
{
    bool isDark = false;
    juce::Colour window, sidebar, panel, control, text, secondaryText, separator, accent, ink, onAccent;
    juce::Colour toolbar, content, selection, selectionUnfocused, sidebarSelection, tertiaryText, controlBorder, link;

    static Palette light();
    static Palette dark();
};

namespace Theme
{
    /** Refined teal accent, readable on graphite and on light surfaces. */
    juce::Colour accent();
    /** Corner radius of panels and cards. */
    inline constexpr float corner = 10.0f;
    /** Height of the unified toolbar row (macOS: the transparent title bar). */
    inline constexpr int toolbarHeight = 52;
    juce::Colour stemColour (StemKind stem);
    /** Whether `mode` shows the dark palette when the OS is (not) in dark mode. */
    bool resolvesToDark (AppearanceMode mode, bool systemIsDark);
    /** A theme colour for `component`: from its LookAndFeel when that is a
        themed one, otherwise the light palette (components may be painted
        before the app installs its LookAndFeel, e.g. in tests). */
    juce::Colour colour (const juce::Component& component, ThemeColourIds id);
    /** SwiftUI `Color.secondary.opacity (opacity)`: the translucent secondary
        label colour with its alpha multiplied. */
    juce::Colour secondary (const juce::Component& component, float opacity);
    /** The app's guitar glyph (SF Symbol "guitars" stand-in), fitted into `area`. */
    juce::Path guitarGlyph (juce::Rectangle<float> area);

    /** Button styles read by GcLookAndFeel from the button's "gcStyle" property. */
    inline constexpr const char* styleProperty = "gcStyle";
    inline constexpr const char* sidebarStyle = "sidebar";       ///< flat, left-aligned, highlighted when on
    inline constexpr const char* prominentStyle = "prominent";   ///< accent fill (borderedProminent)
    inline constexpr const char* toolbarStyle = "toolbar";       ///< borderless icon button, highlighted on hover
    inline constexpr const char* linkStyle = "link";             ///< borderless link-coloured text (.buttonStyle(.link))
    inline constexpr const char* switchStyle = "switch";         ///< ToggleButton drawn as a switch (.toggleStyle(.switch))
    void setStyle (juce::Component& component, const char* style);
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
