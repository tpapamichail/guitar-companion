// FretDiagram: the Swift canvas maths and the rendered barre / muted / open
// strings (ChordGuideView.swift `FretDiagram`).
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "gc/gui/Snapshot.h"
#include "gc/gui/practice/FretDiagram.h"
#include "gui/lyrics/PracticeFixture.h"

using Catch::Matchers::WithinAbs;

namespace
{
gc::GuitarShape openC()
{
    gc::GuitarShape shape;
    shape.frets = { std::nullopt, 3, 2, 0, 1, 0 };
    shape.fingers = { std::nullopt, 3, 2, std::nullopt, 1, std::nullopt };
    return shape;
}

gc::GuitarShape barreF()
{
    gc::GuitarShape shape;
    shape.frets = { 1, 3, 3, 2, 1, 1 };
    shape.fingers = { 1, 3, 4, 2, 1, 1 };
    shape.barre = gc::GuitarShape::StringRange { 0, 5 };
    return shape;
}

gc::GuitarShape movableA5()
{
    gc::GuitarShape shape;
    shape.frets = { std::nullopt, 5, 7, 7, 6, 5 };
    shape.fingers = { std::nullopt, 1, 3, 4, 2, 1 };
    shape.firstFret = 5;
    shape.barre = gc::GuitarShape::StringRange { 1, 5 };
    return shape;
}

bool near (juce::Colour a, juce::Colour b, int tolerance = 24)
{
    return std::abs (a.getRed() - b.getRed()) <= tolerance && std::abs (a.getGreen() - b.getGreen()) <= tolerance
           && std::abs (a.getBlue() - b.getBlue()) <= tolerance;
}
} // namespace

TEST_CASE ("FretDiagram geometry follows the Swift canvas maths", "[gui][chordguide]")
{
    const auto g = gc::gui::FretDiagramGeometry::make (openC(), { 0, 0, 106, 98 });
    const auto dx = 106.0f / 6.6f, dy = 98.0f / 5.3f;
    CHECK_THAT (g.dx, WithinAbs (dx, 1e-4));
    CHECK_THAT (g.dy, WithinAbs (dy, 1e-4));
    CHECK_THAT (g.left, WithinAbs (dx * 1.05f, 1e-4));
    CHECK_THAT (g.top, WithinAbs (dy * 0.95f, 1e-4));
    CHECK_THAT (g.radius, WithinAbs (dx * 0.47f, 1e-4));
    CHECK_THAT (g.grid.getWidth(), WithinAbs (dx * 5, 1e-3));
    CHECK_THAT (g.grid.getHeight(), WithinAbs (dy * 4, 1e-3));
    REQUIRE (g.stringX.size() == 6);
    CHECK_THAT (g.stringX[5], WithinAbs (g.left + 5 * dx, 1e-3));
    CHECK_THAT (g.markerY, WithinAbs (g.top * 0.38f, 1e-4));
}

TEST_CASE ("FretDiagram geometry: open C has a nut, a muted low E and two open strings", "[gui][chordguide]")
{
    const auto g = gc::gui::FretDiagramGeometry::make (openC(), { 0, 0, 106, 98 });
    CHECK (g.showsNut);
    CHECK_FALSE (g.fretNumber.has_value());
    CHECK (g.mutedStrings == std::vector<int> { 0 });
    CHECK (g.openStrings == std::vector<int> { 3, 5 });
    CHECK_FALSE (g.barre.has_value());
    REQUIRE (g.dots.size() == 3);
    CHECK (g.dots[0].string == 1);
    CHECK (g.dots[0].finger == 3);
    CHECK_THAT (g.dots[0].centre.x, WithinAbs (g.left + g.dx, 1e-3));
    CHECK_THAT (g.dots[0].centre.y, WithinAbs (g.top + 2.5f * g.dy, 1e-3)); // fret 3
    CHECK (g.dots[2].string == 4);
    CHECK_THAT (g.dots[2].centre.y, WithinAbs (g.top + 0.5f * g.dy, 1e-3)); // fret 1
}

TEST_CASE ("FretDiagram geometry: a barre replaces the index-finger dots", "[gui][chordguide]")
{
    const auto g = gc::gui::FretDiagramGeometry::make (barreF(), { 0, 0, 106, 98 });
    REQUIRE (g.barre.has_value());
    CHECK_THAT (g.barre->getX(), WithinAbs (g.left - g.radius, 1e-3));
    CHECK_THAT (g.barre->getWidth(), WithinAbs (5 * g.dx + 2 * g.radius, 1e-3));
    CHECK_THAT (g.barre->getCentreY(), WithinAbs (g.top + g.dy / 2, 1e-3));
    REQUIRE (g.dots.size() == 3);
    for (const auto& dot : g.dots)
        CHECK (dot.finger != 1);
    CHECK (g.mutedStrings.empty());
    CHECK (g.openStrings.empty());
}

TEST_CASE ("FretDiagram geometry: a movable shape shows its starting fret instead of the nut", "[gui][chordguide]")
{
    const auto g = gc::gui::FretDiagramGeometry::make (movableA5(), { 0, 0, 106, 98 });
    CHECK_FALSE (g.showsNut);
    CHECK (g.fretNumber == 5);
    REQUIRE (g.dots.size() == 3);
    // Fret 7 is the third row when the diagram starts at fret 5.
    CHECK_THAT (g.dots[0].centre.y, WithinAbs (g.top + 2.5f * g.dy, 1e-3));
    REQUIRE (g.barre.has_value());
    CHECK_THAT (g.barre->getX(), WithinAbs (g.left + g.dx - g.radius, 1e-3));
}

TEST_CASE ("FretDiagram renders the barre, finger colours and an empty muted string", "[gui][chordguide][snapshot]")
{
    gc::gui::FretDiagram diagram;
    diagram.setSize (152, 142);
    diagram.setShape (barreF());
    const auto image = gc::gui::renderSnapshot (diagram, 1.0f);
    const auto g = gc::gui::FretDiagramGeometry::make (barreF(), { 0, 0, 152, 142 });

    // Barre: index-finger colour between two strings (away from the "1").
    const auto barreY = (int) g.barre->getCentreY();
    CHECK (near (image.getPixelAt ((int) (g.left + 0.5f * g.dx), barreY), gc::gui::FretDiagram::fingerColour (1)));
    // Ring finger (3) on string 1 and little finger (4) on string 2, sampled beside the number.
    for (const auto& dot : g.dots)
    {
        const auto sample = image.getPixelAt ((int) (dot.centre.x - 0.75f * g.radius), (int) dot.centre.y);
        INFO ("finger " << dot.finger);
        CHECK (near (sample, gc::gui::FretDiagram::fingerColour (dot.finger)));
    }

    gc::gui::FretDiagram open;
    open.setSize (152, 142);
    open.setShape (openC());
    const auto openImage = gc::gui::renderSnapshot (open, 1.0f);
    const auto og = gc::gui::FretDiagramGeometry::make (openC(), { 0, 0, 152, 142 });
    // The muted low E has no dot on any fret; its string line is the only ink there.
    for (int fret = 0; fret < 4; ++fret)
    {
        const auto pixel = openImage.getPixelAt ((int) (og.stringX[0] + og.radius * 0.6f), (int) (og.top + ((float) fret + 0.5f) * og.dy));
        for (int finger = 1; finger <= 4; ++finger)
            CHECK_FALSE (near (pixel, gc::gui::FretDiagram::fingerColour (finger), 30));
    }
    // The open-string ring is drawn above the nut: its outline is dark, its centre is not.
    const auto ringX = (int) og.stringX[3];
    const auto ringY = (int) og.markerY;
    bool inkOnRing = false;
    for (int dx = -(int) og.radius; dx <= (int) og.radius; ++dx)
        inkOnRing = inkOnRing || openImage.getPixelAt (ringX + dx, ringY).getBrightness() < 0.5f;
    CHECK (inkOnRing);
}

TEST_CASE ("FretDiagram describes the frets for accessibility", "[gui][chordguide]")
{
    gc::test::ScopedLanguage english ("en");
    CHECK (gc::gui::FretDiagram::fretsDescription (openC()) == "muted, 3, 2, 0, 1, 0");
    gc::gui::FretDiagram diagram;
    diagram.setShape (openC());
    CHECK (diagram.getTitle() == "Frets from low E to high E");
    CHECK (diagram.getDescription() == "muted, 3, 2, 0, 1, 0");
    CHECK (diagram.getTooltip().startsWith ("Low E to high E."));
}
