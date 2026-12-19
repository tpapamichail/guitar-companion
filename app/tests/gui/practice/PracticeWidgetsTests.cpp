// Glyphs and the icon button shared by the practice view, mixer and transport.
#include <catch2/catch_test_macros.hpp>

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
