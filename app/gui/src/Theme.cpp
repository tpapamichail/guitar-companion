#include "gc/gui/Theme.h"

#include "gc/gui/GcLookAndFeel.h"

namespace gc::gui
{
namespace
{
juce::Colour rgb (float r, float g, float b) { return juce::Colour::fromFloatRGBA (r, g, b, 1.0f); }
} // namespace

// Light and dark follow the macOS 27 semantic colours as the Swift app shows
// them: controlBackgroundColor for the list and cards, labelColor and friends
// (translucent, like AppKit), the grey sidebar and toolbar materials and the
// accent-blue list selection. The detail column's backdrop and the sidebar
// were measured on screen (light) and in the Swift debug snapshots (dark).
Palette Palette::light()
{
    Palette p;
    p.isDark = false;
    p.window = juce::Colour (0xfff1f1f0);
    p.toolbar = juce::Colour (0xffececec);
    p.sidebar = juce::Colour (0xffe5e5e5);
    p.content = juce::Colour (0xffffffff);
    p.panel = p.content;
    p.control = juce::Colour (0xffffffff);
    p.controlBorder = juce::Colours::black.withAlpha (0.14f);
    p.text = juce::Colours::black.withAlpha (0.847f);
    p.secondaryText = juce::Colours::black.withAlpha (0.498f);
    p.tertiaryText = juce::Colours::black.withAlpha (0.259f);
    p.separator = juce::Colour (0xffd9d9d9);
    p.selection = juce::Colour (0xff0064e1);
    p.selectionUnfocused = juce::Colour (0xffdcdcdc);
    p.sidebarSelection = juce::Colours::black.withAlpha (0.1f);
    p.link = juce::Colour (0xff0068da);
    p.accent = Theme::accent();
    p.ink = rgb (0.0f, 0.39f, 0.35f);
    p.onAccent = juce::Colours::white;
    return p;
}

Palette Palette::dark()
{
    Palette p;
    p.isDark = true;
    p.window = juce::Colour (0xff28282b);
    p.toolbar = juce::Colour (0xff323232);
    p.sidebar = juce::Colour (0xff282828);
    p.content = juce::Colour (0xff1e1e1e);
    p.panel = p.content;
    p.control = juce::Colour (0xff5a5a5a);
    p.controlBorder = juce::Colours::white.withAlpha (0.08f);
    p.text = juce::Colours::white.withAlpha (0.847f);
    p.secondaryText = juce::Colours::white.withAlpha (0.549f);
    p.tertiaryText = juce::Colours::white.withAlpha (0.247f);
    p.separator = juce::Colour (0xff464646);
    p.selection = juce::Colour (0xff0059d1);
    p.selectionUnfocused = juce::Colour (0xff464646);
    p.sidebarSelection = juce::Colours::white.withAlpha (0.1f);
    p.link = juce::Colour (0xff419cff);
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

juce::Colour Theme::secondary (const juce::Component& component, float opacity)
{
    return colour (component, secondaryTextColourId).withMultipliedAlpha (opacity);
}

juce::Path Theme::guitarGlyph (juce::Rectangle<float> area)
{
    // Designed in a 10 × 12 unit box: two overlapping bouts, neck and head.
    // Non-zero winding fills the overlaps; the sound hole is wound the other
    // way inside the lower bout only, so it is cut out.
    juce::Path guitar;
    guitar.addEllipse (0.0f, 6.0f, 10.0f, 6.0f);
    guitar.addEllipse (1.5f, 3.2f, 7.0f, 5.0f);
    guitar.addRectangle (4.4f, 0.8f, 1.2f, 4.0f);
    guitar.addRoundedRectangle (3.8f, 0.0f, 2.4f, 1.5f, 0.4f);
    juce::Path hole;
    hole.addEllipse (4.1f, 8.4f, 1.8f, 1.8f);
    hole.applyTransform (juce::AffineTransform::scale (-1.0f, 1.0f, 5.0f, 0.0f));
    guitar.addPath (hole);
    guitar.setUsingNonZeroWinding (true);
    guitar.applyTransform (guitar.getTransformToScaleToFit (area, true));
    return guitar;
}

juce::Colour Theme::colour (const juce::Component& component, ThemeColourIds id)
{
    if (component.isColourSpecified (id) || component.getLookAndFeel().isColourSpecified (id))
        return component.findColour (id);
    const auto p = Palette::light();
    switch (id)
    {
        case windowBackgroundColourId: return p.window;
        case sidebarBackgroundColourId: return p.sidebar;
        case panelBackgroundColourId: return p.panel;
        case controlBackgroundColourId: return p.control;
        case primaryTextColourId: return p.text;
        case secondaryTextColourId: return p.secondaryText;
        case separatorColourId: return p.separator;
        case accentColourId: return p.accent;
        case inkColourId: return p.ink;
        case onAccentTextColourId: return p.onAccent;
        case toolbarBackgroundColourId: return p.toolbar;
        case contentBackgroundColourId: return p.content;
        case selectionColourId: return p.selection;
        case selectionUnfocusedColourId: return p.selectionUnfocused;
        case sidebarSelectionColourId: return p.sidebarSelection;
        case tertiaryTextColourId: return p.tertiaryText;
        case controlBorderColourId: return p.controlBorder;
        case linkColourId: return p.link;
    }
    return p.text;
}

void Theme::setStyle (juce::Component& component, const char* style)
{
    component.getProperties().set (styleProperty, juce::String (style));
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
