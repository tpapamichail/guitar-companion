// The font service: one UI typeface per OS and SwiftUI's text styles as points.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "gc/gui/Typography.h"

using gc::gui::FontWeight;
using gc::gui::TextStyle;
namespace Typography = gc::gui::Typography;

TEST_CASE ("Text styles use the macOS SwiftUI point sizes and weights", "[gui][typography]")
{
    using Typography::spec;
    // Apple HIG, macOS dynamic type sizes (what `.font(.body)` etc. resolve to).
    CHECK (spec (TextStyle::largeTitle).points == 26.0f);
    CHECK (spec (TextStyle::title).points == 22.0f);
    CHECK (spec (TextStyle::title2).points == 17.0f);
    CHECK (spec (TextStyle::title3).points == 15.0f);
    CHECK (spec (TextStyle::headline).points == 13.0f);
    CHECK (spec (TextStyle::headline).weight == FontWeight::bold);
    CHECK (spec (TextStyle::body).points == 13.0f);
    CHECK (spec (TextStyle::body).weight == FontWeight::regular);
    CHECK (spec (TextStyle::callout).points == 12.0f);
    CHECK (spec (TextStyle::subheadline).points == 11.0f);
    CHECK (spec (TextStyle::footnote).points == 10.0f);
    CHECK (spec (TextStyle::caption).points == 10.0f);
    CHECK (spec (TextStyle::caption2).points == 10.0f);
    CHECK (spec (TextStyle::caption2).weight == FontWeight::medium);
}

TEST_CASE ("The UI family is chosen per OS from the installed families", "[gui][typography]")
{
    using Typography::Platform;
    using Typography::preferredFamily;
    // macOS: the hidden system UI family (SF Pro); "SF Pro" by name is not installed by default.
    CHECK (preferredFamily (Platform::mac, {}, {}) == ".AppleSystemUIFont");
    // Windows: Segoe UI Variable (Windows 11) when present, else Segoe UI.
    CHECK (preferredFamily (Platform::windows, { "Arial", "Segoe UI", "Segoe UI Variable Text" }, {}) == "Segoe UI Variable Text");
    CHECK (preferredFamily (Platform::windows, { "Arial", "Segoe UI" }, {}) == "Segoe UI");
    // Linux: the fontconfig default when installed, else Noto Sans, Cantarell, DejaVu Sans.
    CHECK (preferredFamily (Platform::freedesktop, { "DejaVu Sans", "Ubuntu" }, "Ubuntu") == "Ubuntu");
    CHECK (preferredFamily (Platform::freedesktop, { "DejaVu Sans", "Cantarell" }, "Missing Sans") == "Cantarell");
    CHECK (preferredFamily (Platform::freedesktop, { "DejaVu Sans", "Cantarell", "Noto Sans" }, {}) == "Noto Sans");
    CHECK (preferredFamily (Platform::freedesktop, { "DejaVu Sans" }, {}) == "DejaVu Sans");
}

TEST_CASE ("Weights map to typeface style names", "[gui][typography]")
{
    CHECK (Typography::styleName (FontWeight::regular) == "Regular");
    CHECK (Typography::styleName (FontWeight::medium) == "Medium");
    CHECK (Typography::styleName (FontWeight::semibold) == "Semibold");
    CHECK (Typography::styleName (FontWeight::bold) == "Bold");
}

TEST_CASE ("Fonts of a text style resolve to the UI family at the style's size", "[gui][typography]")
{
    const auto body = Typography::font (TextStyle::body);
    CHECK (body.getTypefaceName() == Typography::uiFamily());
    CHECK (body.getHeightInPoints() == Catch::Approx (13.0f));
    const auto headline = Typography::font (TextStyle::headline);
    CHECK (headline.getTypefaceStyle() == "Bold");
    CHECK (Typography::font (TextStyle::body, FontWeight::semibold).getTypefaceStyle() == "Semibold");
    CHECK (Typography::font (11.5f, FontWeight::medium).getHeightInPoints() == Catch::Approx (11.5f));
}

#if JUCE_MAC
TEST_CASE ("On macOS the UI font is SF Pro with AppKit's metrics", "[gui][typography]")
{
    // The typeface really is the system font, in every weight (no Helvetica or
    // Lucida Grande fallback).
    for (auto weight : { FontWeight::regular, FontWeight::medium, FontWeight::semibold, FontWeight::bold })
    {
        const auto typeface = Typography::font (TextStyle::body, weight).getTypefacePtr();
        REQUIRE (typeface != nullptr);
        CHECK (typeface->getName() == ".AppleSystemUIFont");
        CHECK (typeface->getStyle() == Typography::styleName (weight));
    }
    // Widths match NSFont systemFontOfSize: (measured with CoreText on macOS 27):
    // JUCE shapes at 1 pt, so SF's size-specific tracking must be compensated.
    const juce::String text ("Drop audio files here or use Import.");
    const auto width = [&] (float points) {
        return juce::GlyphArrangement::getStringWidth (Typography::font (points, FontWeight::regular), text);
    };
    CHECK (width (10.0f) == Catch::Approx (170.84f).margin (1.5f));
    CHECK (width (13.0f) == Catch::Approx (213.87f).margin (1.5f));
    CHECK (width (15.0f) == Catch::Approx (241.49f).margin (1.5f));
    CHECK (width (22.0f) == Catch::Approx (331.40f).margin (2.0f));
}
#endif

TEST_CASE ("The UI font covers Greek", "[gui][typography]")
{
    const auto font = Typography::font (TextStyle::body);
    const juce::String greek = juce::String::fromUTF8 ("Όλα τα τραγούδια Εισαγωγή ήχου… ΆΈΉΊΌΎΏϊΰ");
    auto typeface = font.getTypefacePtr();
    REQUIRE (typeface != nullptr);
    // Every character has a glyph in the UI family itself (no fallback font).
    for (auto c : greek)
        CHECK (typeface->getNominalGlyphForCodepoint (c).has_value());
    CHECK (font.findSuitableFontForText (greek).getTypefaceName() == font.getTypefaceName());
}
