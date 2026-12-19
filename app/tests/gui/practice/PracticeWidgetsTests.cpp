// Glyphs and the icon button shared by the practice view, mixer and transport.
#include <catch2/catch_test_macros.hpp>

#include "gc/gui/GcLookAndFeel.h"
#include "gc/gui/practice/PracticeWidgets.h"

using namespace gc::gui::practice;

TEST_CASE ("Glyphs fill their area and stay inside it", "[gui][practice]")
{
    const juce::Rectangle<float> area (10, 20, 16, 16);
    const std::function<juce::Path (juce::Rectangle<float>)> all[] = {
        glyphs::play, glyphs::pause, glyphs::stop, [] (auto r) { return glyphs::record (r, false); },
        [] (auto r) { return glyphs::record (r, true); }, glyphs::bookmark, glyphs::clear, glyphs::repeat,
        glyphs::pencil, glyphs::trash, [] (auto r) { return glyphs::chevron (r, true); },
        [] (auto r) { return glyphs::chevron (r, false); }, glyphs::checkmark, glyphs::speaker,
        glyphs::metronome, glyphs::sliders, glyphs::note, glyphs::microphone, glyphs::dial
    };
    for (const auto& glyph : all)
    {
        const auto path = glyph (area);
        CHECK_FALSE (path.isEmpty());
        CHECK (area.expanded (0.5f).contains (path.getBounds()));
        CHECK (path.getBounds().getWidth() > 4.0f);
    }
}

TEST_CASE ("An icon button is wide enough for its glyph and text", "[gui][practice]")
{
    IconButton button ("bookmark", glyphs::bookmark);
    const auto bare = button.idealWidth();
    CHECK (bare >= 20);
    button.setText ("12");
    CHECK (button.idealWidth() > bare);
    CHECK (button.text() == "12");
    CHECK (button.getComponentID() == "bookmark");
}

namespace
{
juce::Image renderWith (juce::Component& component, gc::gui::GcLookAndFeel& laf, juce::Colour background)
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

bool near (juce::Colour a, juce::Colour b, int tolerance)
{
    return std::abs (a.getRed() - b.getRed()) <= tolerance && std::abs (a.getGreen() - b.getGreen()) <= tolerance
           && std::abs (a.getBlue() - b.getBlue()) <= tolerance;
}

int countIn (const juce::Image& image, juce::Rectangle<int> area, juce::Colour colour, int tolerance = 12)
{
    int count = 0;
    for (int y = area.getY(); y < area.getBottom(); ++y)
        for (int x = area.getX(); x < area.getRight(); ++x)
            count += near (image.getPixelAt (x, y), colour, tolerance) ? 1 : 0;
    return count;
}
} // namespace

TEST_CASE ("A toggled bordered icon button draws its glyph and text on the tint", "[gui][practice]")
{
    // SwiftUI .toggleStyle(.button) when on: the tint fill with white content
    // (the Click button of the tempo bar).
    gc::gui::GcLookAndFeel laf;
    laf.setPalette (gc::gui::Palette::light());
    IconButton click ("metronome", glyphs::metronome);
    click.setBordered (true);
    click.setText ("Click");
    click.setSize (click.idealWidth(), 24);
    click.setToggleState (true, juce::dontSendNotification);
    const auto image = renderWith (click, laf, juce::Colours::white);
    CHECK (countIn (image, image.getBounds(), gc::gui::Theme::accent()) > 200);
    CHECK (countIn (image, image.getBounds().reduced (4), juce::Colours::white, 30) > 20);
}

TEST_CASE ("Pull-down buttons show a tinted chevron badge after their label", "[gui][practice]")
{
    // A bordered SwiftUI Menu (Export, the key, the mix preset).
    gc::gui::GcLookAndFeel laf;
    laf.setPalette (gc::gui::Palette::light());
    IconButton menu ("export", glyphs::share);
    menu.setText ("Export");
    menu.setBordered (true);
    const auto plainWidth = menu.idealWidth();
    menu.setMenuIndicator (IconButton::MenuIndicator::badge);
    CHECK (menu.idealWidth() >= plainWidth + 15); // 6 gap + 16 badge + 3 inset - 10 padding
    menu.setSize (menu.idealWidth(), 24);
    const auto image = renderWith (menu, laf, juce::Colours::white);
    const auto w = image.getWidth();
    CHECK (countIn (image, { w - 22, 0, 22, 24 }, gc::gui::Theme::accent()) > 80);
    CHECK (countIn (image, { 0, 0, w - 24, 24 }, gc::gui::Theme::accent()) == 0);
}

TEST_CASE ("Borderless menu buttons end with a small chevron", "[gui][practice]")
{
    // .menuStyle(.borderlessButton): "≈4/4 ⌄", the tempo corrections, the song options.
    IconButton meter ("meter", {});
    meter.setText ("4/4");
    const auto plainWidth = meter.idealWidth();
    meter.setMenuIndicator (IconButton::MenuIndicator::chevron);
    CHECK (meter.idealWidth() >= plainWidth + 10);
    CHECK (meter.menuIndicator() == IconButton::MenuIndicator::chevron);
}

TEST_CASE ("Link buttons use the link colour", "[gui][practice]")
{
    IconButton reset ("reset", {});
    reset.setTint (gc::gui::linkColourId);
    CHECK (reset.tintId() == gc::gui::linkColourId);
}

TEST_CASE ("The stepper stacks a narrow up and down arrow like NSStepper", "[gui][practice]")
{
    Stepper stepper ("pitch");
    int steps = 0;
    stepper.onStep = [&] (int delta) { steps += delta; };
    stepper.setSize (Stepper::preferredWidth, Stepper::preferredHeight);
    auto& up = stepper.upButton();
    auto& down = stepper.downButton();
    CHECK (up.getComponentID() == "pitchUp");
    CHECK (down.getComponentID() == "pitchDown");
    CHECK (Stepper::preferredWidth <= 16);
    CHECK (up.getBottom() <= down.getY());
    up.onClick();
    up.onClick();
    down.onClick();
    CHECK (steps == 1);
}

TEST_CASE ("Choice buttons are a tinted or grey rounded fill with a check mark when selected", "[gui][practice]")
{
    // The practice preset row and the guitar tones: .buttonStyle(.plain) with
    // accent.opacity(0.18) when selected, secondary.opacity(0.1) otherwise.
    gc::gui::GcLookAndFeel laf;
    laf.setPalette (gc::gui::Palette::light());
    gc::gui::practice::ChoiceButton choice ("tone.lead");
    CHECK (choice.getComponentID() == "tone.lead");
    choice.setButtonText ("Lead");
    choice.setSize (160, 34);
    const auto white = juce::Colours::white;
    auto off = renderWith (choice, laf, white);
    const auto grey = white.overlaidWith (gc::gui::Theme::colour (choice, gc::gui::secondaryTextColourId).withMultipliedAlpha (0.09f));
    CHECK (near (off.getPixelAt (12, 4), grey, 3));
    choice.setToggleState (true, juce::dontSendNotification);
    auto on = renderWith (choice, laf, white);
    const auto tint = white.overlaidWith (gc::gui::Theme::accent().withAlpha (0.18f));
    CHECK (near (on.getPixelAt (12, 4), tint, 3));
    // The check mark and the label are drawn in the ink colour.
    CHECK (countIn (on, on.getBounds(), gc::gui::Theme::colour (choice, gc::gui::inkColourId), 40) > 20);
}
