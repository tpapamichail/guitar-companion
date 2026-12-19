// GcLookAndFeel's macOS-like controls, checked on rendered pixels.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "gc/gui/GcLookAndFeel.h"
#include "gc/gui/Theme.h"
#include "gc/gui/Typography.h"

using gc::gui::GcLookAndFeel;
using gc::gui::Palette;
namespace Theme = gc::gui::Theme;

namespace
{
juce::Image render (juce::Component& component, GcLookAndFeel& laf, juce::Colour background)
{
    component.setLookAndFeel (&laf);
    juce::Image image (juce::Image::ARGB, component.getWidth(), component.getHeight(), true, juce::SoftwareImageType());
    {
        juce::Graphics g (image);
        g.fillAll (background);
        component.paintEntireComponent (g, true);
    }
    component.setLookAndFeel (nullptr);
    return image;
}

bool near (juce::Colour a, juce::Colour b, int tolerance = 6)
{
    return std::abs (a.getRed() - b.getRed()) <= tolerance && std::abs (a.getGreen() - b.getGreen()) <= tolerance
           && std::abs (a.getBlue() - b.getBlue()) <= tolerance;
}

int countNear (const juce::Image& image, juce::Colour colour, int tolerance = 6)
{
    int count = 0;
    for (int y = 0; y < image.getHeight(); ++y)
        for (int x = 0; x < image.getWidth(); ++x)
            count += near (image.getPixelAt (x, y), colour, tolerance) ? 1 : 0;
    return count;
}
} // namespace

TEST_CASE ("The LookAndFeel uses the UI typeface for every default font", "[gui][lookandfeel]")
{
    GcLookAndFeel laf;
    juce::TextButton button ("Import Audio…");
    button.setSize (120, 28);
    const auto font = laf.getTextButtonFont (button, 28);
    CHECK (font.getTypefaceName() == gc::gui::Typography::uiFamily());
    CHECK (font.getHeightInPoints() == gc::gui::Typography::font (gc::gui::TextStyle::body).getHeightInPoints());
    // Fonts made without a name (views not yet on Typography) get the UI family too.
    auto plain = laf.getTypefaceForFont (juce::Font (juce::FontOptions (13.0f)));
    REQUIRE (plain != nullptr);
    CHECK (plain->getName() == juce::Font (gc::gui::Typography::font (13.0f)).getTypefacePtr()->getName());
}

TEST_CASE ("Bordered controls use macOS corner radii", "[gui][lookandfeel]")
{
    CHECK (GcLookAndFeel::controlCorner (22.0f) == Catch::Approx (6.0f));
    CHECK (GcLookAndFeel::controlCorner (28.0f) == Catch::Approx (7.0f));
    CHECK (GcLookAndFeel::controlCorner (16.0f) == Catch::Approx (5.0f));
}

TEST_CASE ("Push buttons are white with a rim in light mode, prominent ones take the tint", "[gui][lookandfeel]")
{
    GcLookAndFeel laf;
    laf.setPalette (Palette::light());
    const auto window = Palette::light().window;
    juce::TextButton plain;
    plain.setSize (120, 28);
    auto image = render (plain, laf, window);
    CHECK (near (image.getPixelAt (60, 14), juce::Colours::white, 2));
    CHECK_FALSE (near (image.getPixelAt (60, 0), window, 1)); // rim at the top edge

    juce::TextButton prominent;
    Theme::setStyle (prominent, Theme::prominentStyle);
    prominent.setSize (120, 28);
    image = render (prominent, laf, window);
    CHECK (near (image.getPixelAt (60, 14), Theme::accent(), 10));
}

TEST_CASE ("Pop-up buttons show a tinted chevron badge on the right", "[gui][lookandfeel]")
{
    GcLookAndFeel laf;
    laf.setPalette (Palette::light());
    juce::ComboBox box;
    box.addItem ("D minor", 1);
    box.setSelectedId (1);
    box.setSize (180, 24);
    const auto image = render (box, laf, Palette::light().window);
    int left = 0, right = 0;
    for (int y = 0; y < 24; ++y)
        for (int x = 0; x < 180; ++x)
            if (near (image.getPixelAt (x, y), Theme::accent(), 12))
                ++(x > 150 ? right : left);
    CHECK (right > 80);
    CHECK (left == 0);
}

TEST_CASE ("Switches fill with the tint when on and stay grey when off", "[gui][lookandfeel]")
{
    GcLookAndFeel laf;
    laf.setPalette (Palette::light());
    juce::ToggleButton toggle ("Steady music during vocals");
    Theme::setStyle (toggle, Theme::switchStyle);
    toggle.setSize (260, 22);
    auto off = render (toggle, laf, juce::Colours::white);
    CHECK (countNear (off, Theme::accent(), 12) == 0);
    toggle.setToggleState (true, juce::dontSendNotification);
    auto on = render (toggle, laf, juce::Colours::white);
    CHECK (countNear (on, Theme::accent(), 12) > 100);
}

TEST_CASE ("Menus highlight the hovered item in the selection blue with white text", "[gui][lookandfeel]")
{
    GcLookAndFeel laf;
    laf.setPalette (Palette::light());
    juce::Image image (juce::Image::ARGB, 200, 24, true, juce::SoftwareImageType());
    {
        juce::Graphics g (image);
        laf.drawPopupMenuItem (g, { 0, 0, 200, 24 }, false, true, true, false, false, "Title", {}, nullptr, nullptr);
    }
    CHECK (near (image.getPixelAt (100, 12), Palette::light().selection, 4));
    CHECK (countNear (image, juce::Colours::white, 30) > 10);
}

TEST_CASE ("Linear progress bars are a thin grey capsule filled with the tint", "[gui][lookandfeel]")
{
    // macOS ProgressView(value:): a 6 pt capsule, track #f2f2f2 on a white card, tint fill.
    GcLookAndFeel laf;
    laf.setPalette (Palette::light());
    double value = 0.5;
    juce::ProgressBar bar (value);
    bar.setPercentageDisplay (false);
    bar.setSize (200, 6);
    auto image = render (bar, laf, juce::Colours::white);
    CHECK (near (image.getPixelAt (150, 3), juce::Colour (0xfff2f2f2), 4));
    CHECK (near (image.getPixelAt (50, 3), Theme::accent(), 10));
    // No frame: the ends are rounded off into the background.
    CHECK (image.getPixelAt (0, 0).getBrightness() > 0.85f);
}
