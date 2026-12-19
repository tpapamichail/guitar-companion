#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "gc/gui/GcLookAndFeel.h"
#include "gc/gui/Theme.h"

using gc::gui::AppearanceMode;
using gc::gui::Palette;

TEST_CASE ("Appearance modes resolve against the OS setting", "[gui][theme]")
{
    using gc::gui::Theme::resolvesToDark;
    CHECK_FALSE (resolvesToDark (AppearanceMode::light, true));
    CHECK (resolvesToDark (AppearanceMode::dark, false));
    CHECK (resolvesToDark (AppearanceMode::system, true));
    CHECK_FALSE (resolvesToDark (AppearanceMode::system, false));
}

TEST_CASE ("Palettes keep the Swift accent and differ between light and dark", "[gui][theme]")
{
    const auto light = Palette::light();
    const auto dark = Palette::dark();
    CHECK (gc::gui::Theme::accent() == juce::Colour::fromFloatRGBA (0.10f, 0.68f, 0.62f, 1.0f));
    CHECK (light.accent == gc::gui::Theme::accent());
    CHECK (dark.accent == gc::gui::Theme::accent());
    CHECK_FALSE (light.isDark);
    CHECK (dark.isDark);
    // Text contrasts with its background in both.
    CHECK (light.text.getPerceivedBrightness() < 0.3f);
    CHECK (light.window.getPerceivedBrightness() > 0.8f);
    CHECK (dark.text.getPerceivedBrightness() > 0.8f);
    CHECK (dark.window.getPerceivedBrightness() < 0.2f);
    // Ink: Swift's light/dark variants.
    CHECK (light.ink == juce::Colour::fromFloatRGBA (0.0f, 0.39f, 0.35f, 1.0f));
    CHECK (dark.ink == juce::Colour::fromFloatRGBA (0.35f, 0.90f, 0.81f, 1.0f));
}

TEST_CASE ("Stem colours follow Theme.swift", "[gui][theme]")
{
    using gc::gui::Theme::stemColour;
    CHECK (stemColour (gc::StemKind::vocals) == juce::Colour::fromFloatRGBA (0.95f, 0.55f, 0.35f, 1.0f));
    CHECK (stemColour (gc::StemKind::guitar) == gc::gui::Theme::accent());
    CHECK (stemColour (gc::StemKind::other) == juce::Colours::grey);
}

TEST_CASE ("ThemeController switches the LookAndFeel colours and follows the OS in system mode", "[gui][theme]")
{
    bool systemDark = true;
    gc::gui::ThemeController theme ([&] { return systemDark; }, false);
    auto& laf = theme.lookAndFeel();

    // Starts in system mode.
    CHECK (theme.isDark());
    CHECK (laf.findColour (gc::gui::windowBackgroundColourId) == Palette::dark().window);
    CHECK (laf.findColour (juce::ResizableWindow::backgroundColourId) == Palette::dark().window);

    theme.apply (AppearanceMode::light);
    CHECK_FALSE (theme.isDark());
    CHECK (laf.findColour (gc::gui::windowBackgroundColourId) == Palette::light().window);
    CHECK (laf.findColour (juce::Label::textColourId) == Palette::light().text);

    // OS changes are ignored unless the mode is system.
    systemDark = true;
    theme.darkModeSettingChanged();
    CHECK_FALSE (theme.isDark());

    theme.apply (AppearanceMode::system);
    CHECK (theme.isDark());
    systemDark = false;
    theme.darkModeSettingChanged();
    CHECK_FALSE (theme.isDark());
    CHECK (laf.findColour (gc::gui::primaryTextColourId) == Palette::light().text);
}

TEST_CASE ("ThemeController installs its LookAndFeel as the default and removes it again", "[gui][theme]")
{
    {
        gc::gui::ThemeController theme ([] { return false; });
        CHECK (&juce::LookAndFeel::getDefaultLookAndFeel() == &theme.lookAndFeel());
        juce::Label label;
        theme.apply (AppearanceMode::dark);
        CHECK (label.findColour (gc::gui::panelBackgroundColourId) == Palette::dark().panel);
    }
    CHECK (dynamic_cast<gc::gui::GcLookAndFeel*> (&juce::LookAndFeel::getDefaultLookAndFeel()) == nullptr);
}

TEST_CASE ("Light theme slider thumbs stand out from a white panel", "[gui][theme]")
{
    // The Swift sliders' white knob has a grey rim and shadow; a plain white
    // circle vanishes on the light panel.
    gc::gui::GcLookAndFeel laf;
    laf.setPalette (Palette::light());
    struct Panel final : juce::Component
    {
        void paint (juce::Graphics& g) override { g.fillAll (Palette::light().panel); }
    } panel;
    panel.setLookAndFeel (&laf);
    juce::Slider slider (juce::Slider::LinearHorizontal, juce::Slider::NoTextBox);
    slider.setRange (0.0, 1.0);
    slider.setValue (0.5);
    panel.setSize (200, 24);
    slider.setBounds (panel.getLocalBounds());
    panel.addAndMakeVisible (slider);

    const auto image = panel.createComponentSnapshot (panel.getLocalBounds(), true, 1.0f);
    const auto thumb = slider.getLookAndFeel().getSliderLayout (slider).sliderBounds.getCentre();
    const auto background = Palette::light().panel.getPerceivedBrightness();
    // Above the track (rows 1…cy-4 of the thumb's column): the rim must be visible.
    float contrast = 0.0f;
    for (int y = 1; y < thumb.y - 3; ++y)
        contrast = std::max (contrast, std::abs (image.getPixelAt (thumb.x, y).getPerceivedBrightness() - background));
    CHECK (contrast > 0.2f);
    panel.removeChildComponent (&slider);
    panel.setLookAndFeel (nullptr);
}

TEST_CASE ("Palettes follow the macOS 27 semantic colours the Swift app shows", "[gui][theme]")
{
    // Measured in the Swift app (debug snapshots and a screenshot) and from
    // NSColor in each appearance.
    const auto light = Palette::light();
    const auto dark = Palette::dark();
    // Content column and cards: controlBackgroundColor.
    CHECK (light.content == juce::Colour (0xffffffff));
    CHECK (dark.content == juce::Colour (0xff1e1e1e));
    CHECK (light.panel == light.content);
    CHECK (dark.panel == dark.content);
    // The detail column's backdrop: measured on the Swift window (composited,
    // CGWindowListCreateImage) — light #f1f1f0 (active window), dark #28282b.
    CHECK (light.window == juce::Colour (0xfff1f1f0));
    CHECK (dark.window == juce::Colour (0xff28282b));
    // Unified toolbar band over the columns.
    CHECK (light.toolbar == juce::Colour (0xffececec));
    CHECK (dark.toolbar == juce::Colour (0xff323232));
    // Sidebar (vibrant sidebar material over a neutral desktop).
    CHECK (light.sidebar == juce::Colour (0xffe5e5e5));
    CHECK (dark.sidebar == juce::Colour (0xff282828));
    // List selection: selectedContentBackgroundColor (system accent blue), white text;
    // unemphasized when the list is not focused.
    CHECK (light.selection == juce::Colour (0xff0064e1));
    CHECK (dark.selection == juce::Colour (0xff0059d1));
    CHECK (light.selectionUnfocused == juce::Colour (0xffdcdcdc));
    CHECK (dark.selectionUnfocused == juce::Colour (0xff464646));
    // Sidebar selection: a neutral grey tint, not the accent.
    CHECK (light.sidebarSelection == juce::Colours::black.withAlpha (0.1f));
    CHECK (dark.sidebarSelection == juce::Colours::white.withAlpha (0.1f));
    // Labels: labelColor / secondaryLabelColor / tertiaryLabelColor.
    CHECK (light.text == juce::Colours::black.withAlpha (0.847f));
    CHECK (light.secondaryText == juce::Colours::black.withAlpha (0.498f));
    CHECK (light.tertiaryText == juce::Colours::black.withAlpha (0.259f));
    CHECK (dark.text == juce::Colours::white.withAlpha (0.847f));
    CHECK (dark.secondaryText == juce::Colours::white.withAlpha (0.549f));
    CHECK (dark.tertiaryText == juce::Colours::white.withAlpha (0.247f));
    // The Swift tint stays the teal accent.
    CHECK (light.accent == gc::gui::Theme::accent());
}

TEST_CASE ("Secondary fills multiply the translucent label colour like SwiftUI's .secondary.opacity", "[gui][theme]")
{
    // Color.secondary.opacity(0.55) is secondaryLabelColor (black at 49.8 %)
    // at 55 % of that alpha, not black at 55 %.
    juce::Component plain;
    const auto fill = gc::gui::Theme::secondary (plain, 0.55f);
    CHECK (fill.getRed() == 0);
    CHECK (fill.getFloatAlpha() == Catch::Approx (0.498f * 0.55f).margin (0.01));
    gc::gui::GcLookAndFeel laf;
    laf.setPalette (Palette::dark());
    plain.setLookAndFeel (&laf);
    const auto darkFill = gc::gui::Theme::secondary (plain, 0.10f);
    CHECK (darkFill.getRed() == 255);
    CHECK (darkFill.getFloatAlpha() == Catch::Approx (0.549f * 0.10f).margin (0.01));
    plain.setLookAndFeel (nullptr);
}
