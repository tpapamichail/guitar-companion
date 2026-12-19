#include "gc/gui/Theme.h"

#include "gc/gui/GcLookAndFeel.h"

namespace gc::gui
{
namespace
{
juce::Colour rgb (float r, float g, float b) { return juce::Colour::fromFloatRGBA (r, g, b, 1.0f); }
} // namespace

// Light and dark follow the macOS system colours the SwiftUI views used
// (windowBackground, controlBackground, label, secondaryLabel, separator).
Palette Palette::light()
{
    Palette p;
    p.isDark = false;
    p.window = juce::Colour (0xffececec);
    p.sidebar = juce::Colour (0xffe3e3e6);
    p.panel = juce::Colour (0xffffffff);
    p.control = juce::Colour (0xfff4f4f5);
    p.text = juce::Colour (0xff1d1d1f);
    p.secondaryText = juce::Colour (0xff7a7a7f);
    p.separator = juce::Colour (0xffd5d5d8);
    p.accent = Theme::accent();
    p.ink = rgb (0.0f, 0.39f, 0.35f);
    p.onAccent = juce::Colours::white;
    return p;
}

Palette Palette::dark()
{
    Palette p;
    p.isDark = true;
    p.window = juce::Colour (0xff1e1e1e);
    p.sidebar = juce::Colour (0xff262628);
    p.panel = juce::Colour (0xff2a2a2b);
    p.control = juce::Colour (0xff3a3a3c);
    p.text = juce::Colour (0xffebebf0);
    p.secondaryText = juce::Colour (0xff98989d);
    p.separator = juce::Colour (0xff3d3d40);
    p.accent = Theme::accent();
    p.ink = rgb (0.35f, 0.90f, 0.81f);
    p.onAccent = juce::Colours::white;
    return p;
}

juce::Colour Theme::accent() { return rgb (0.10f, 0.68f, 0.62f); }

juce::Colour Theme::stemColour (StemKind stem)
{
    switch (stem)
    {
        case StemKind::vocals: return rgb (0.95f, 0.55f, 0.35f);
        case StemKind::instrumental: return rgb (0.35f, 0.62f, 0.95f);
        case StemKind::drums: return rgb (0.85f, 0.40f, 0.55f);
        case StemKind::bass: return rgb (0.55f, 0.45f, 0.95f);
        case StemKind::guitar: return accent();
        case StemKind::piano: return rgb (0.85f, 0.75f, 0.35f);
        case StemKind::other: return juce::Colours::grey;
    }
    return juce::Colours::grey;
}

bool Theme::resolvesToDark (AppearanceMode mode, bool systemIsDark)
{
    switch (mode)
    {
        case AppearanceMode::light: return false;
        case AppearanceMode::dark: return true;
        case AppearanceMode::system: return systemIsDark;
    }
    return systemIsDark;
}

ThemeController::ThemeController (std::function<bool()> query, bool makeDefault)
    : systemIsDark (std::move (query)), laf (std::make_unique<GcLookAndFeel>())
{
    if (! systemIsDark)
        systemIsDark = [] { return juce::Desktop::getInstance().isDarkModeActive(); };
    refresh();
    if (makeDefault)
    {
        juce::LookAndFeel::setDefaultLookAndFeel (laf.get());
        installedAsDefault = true;
    }
    juce::Desktop::getInstance().addDarkModeSettingListener (this);
}

ThemeController::~ThemeController()
{
    juce::Desktop::getInstance().removeDarkModeSettingListener (this);
    if (installedAsDefault && &juce::LookAndFeel::getDefaultLookAndFeel() == laf.get())
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
}

void ThemeController::apply (AppearanceMode mode)
{
    currentMode = mode;
    refresh();
}

bool ThemeController::isDark() const { return laf->palette().isDark; }

const Palette& ThemeController::palette() const { return laf->palette(); }

void ThemeController::darkModeSettingChanged()
{
    if (currentMode == AppearanceMode::system)
        refresh();
}

void ThemeController::refresh()
{
    const auto dark = Theme::resolvesToDark (currentMode, systemIsDark());
    laf->setPalette (dark ? Palette::dark() : Palette::light());

    // Every window picks up the new colours (components cache nothing).
    auto& desktop = juce::Desktop::getInstance();
    for (int i = desktop.getNumComponents(); --i >= 0;)
        if (auto* component = desktop.getComponent (i))
        {
            component->sendLookAndFeelChange();
            component->repaint();
        }
}
} // namespace gc::gui
