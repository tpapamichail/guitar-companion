#include "gc/gui/practice/FretDiagram.h"

#include "gc/gui/Accessibility.h"
#include "gc/gui/Theme.h"

namespace gc::gui
{
FretDiagramGeometry FretDiagramGeometry::make (const GuitarShape& shape, juce::Rectangle<float> bounds)
{
    FretDiagramGeometry g;
    g.dx = bounds.getWidth() / 6.6f;
    g.dy = bounds.getHeight() / 5.3f;
    g.left = bounds.getX() + g.dx * 1.05f;
    g.top = bounds.getY() + g.dy * 0.95f;
    g.radius = g.dx * 0.47f;
    g.grid = { g.left, g.top, g.dx * 5, g.dy * 4 };
    g.markerY = bounds.getY() + (g.top - bounds.getY()) * 0.38f;

    for (int string = 0; string < 6; ++string)
    {
        g.stringX.push_back (g.left + g.dx * (float) string);
        const auto& fret = shape.frets[(std::size_t) string];
        if (! fret)
            g.mutedStrings.push_back (string);
        else if (*fret == 0)
            g.openStrings.push_back (string);
    }

    g.showsNut = shape.firstFret == 1;
    if (! g.showsNut)
        g.fretNumber = shape.firstFret;

    if (shape.barre)
        g.barre = juce::Rectangle<float> (g.left + (float) shape.barre->lower * g.dx - g.radius, g.top + g.dy / 2 - g.radius,
                                          (float) (shape.barre->upper - shape.barre->lower) * g.dx + g.radius * 2,
                                          g.radius * 2);

    for (int string = 0; string < 6; ++string)
    {
        const auto& fret = shape.frets[(std::size_t) string];
        const auto& finger = shape.fingers[(std::size_t) string];
        if (! fret || ! finger || (*finger == 1 && shape.barre))
            continue;
        const auto y = g.top + ((float) (*fret - shape.firstFret) + 0.5f) * g.dy;
        g.dots.push_back ({ { g.stringX[(std::size_t) string], y }, *finger, string });
    }
    return g;
}

//==============================================================================
FretDiagram::FretDiagram()
{
    setOpaque (false);
    setInterceptsMouseClicks (true, false);
    setTooltip (gc::tr ("Low E to high E. × = mute, ○ = open. Fingers 1–4 run from index to little finger. "
                        "A bar means one finger covers several strings."));
    updateAccessibility();
}

void FretDiagram::setShape (const GuitarShape& shape)
{
    if (shape == currentShape)
        return;
    currentShape = shape;
    updateAccessibility();
    repaint();
}

juce::Colour FretDiagram::fingerColour (int finger)
{
    switch (finger)
    {
        case 1: return juce::Colour::fromFloatRGBA (0.0f, 0.47f, 0.33f, 1.0f);
        case 2: return juce::Colour::fromFloatRGBA (0.77f, 0.22f, 0.18f, 1.0f);
        case 3: return juce::Colour::fromFloatRGBA (0.17f, 0.34f, 0.77f, 1.0f);
        default: return juce::Colour::fromFloatRGBA (0.54f, 0.24f, 0.70f, 1.0f);
    }
}

juce::String FretDiagram::fretsDescription (const GuitarShape& shape)
{
    juce::StringArray parts;
    for (const auto& fret : shape.frets)
        parts.add (fret ? juce::String (*fret) : gc::tr ("muted"));
    return parts.joinIntoString (", ");
}

std::unique_ptr<juce::AccessibilityHandler> FretDiagram::createAccessibilityHandler()
{
    return accessibility::valueHandler (*this, juce::AccessibilityRole::image,
                                        [this] { return fretsDescription (currentShape); });
}

void FretDiagram::updateAccessibility()
{
    setTitle (gc::tr ("Frets from low E to high E"));
    setDescription (fretsDescription (currentShape));
    accessibility::notifyValueChanged (*this);
    setTooltip (gc::tr ("Low E to high E. × = mute, ○ = open. Fingers 1–4 run from index to little finger. "
                        "A bar means one finger covers several strings."));
}

void FretDiagram::paint (juce::Graphics& g)
{
    const auto geometry = FretDiagramGeometry::make (currentShape, getLocalBounds().toFloat());
    const auto ink = Theme::colour (*this, primaryTextColourId);
    const auto& d = geometry;

    const auto text = [&g] (const juce::String& string, float x, float y, juce::Colour colour, float size) {
        g.setColour (colour);
        g.setFont (juce::FontOptions (size, juce::Font::bold));
        g.drawText (string, juce::Rectangle<float> (x - size, y - size * 0.6f, size * 2, size * 1.2f),
                    juce::Justification::centred, false);
    };

    // Strings and frets.
    g.setColour (ink.withMultipliedAlpha (0.55f));
    for (auto x : d.stringX)
        g.drawLine (x, d.top, x, d.grid.getBottom(), 1.0f);
    for (int fret = 0; fret <= 4; ++fret)
    {
        const auto y = d.top + (float) fret * d.dy;
        g.drawLine (d.left, y, d.grid.getRight(), y, 1.0f);
    }

    // Muted and open strings above the nut.
    for (auto string : d.mutedStrings)
        text (juce::String::fromUTF8 ("×"), d.stringX[(std::size_t) string], d.markerY, ink, d.dx * 0.88f);
    g.setColour (ink);
    for (auto string : d.openStrings)
    {
        const auto r = d.radius * 0.42f;
        g.drawEllipse (d.stringX[(std::size_t) string] - r, d.markerY - r, r * 2, r * 2, 1.3f);
    }

    if (d.showsNut)
    {
        g.setColour (ink);
        g.fillRect (juce::Rectangle<float> (d.left - 0.5f, d.top - 1.5f, d.grid.getWidth() + 1, 3));
    }
    else if (d.fretNumber)
    {
        text (juce::String (*d.fretNumber), d.dx * 0.3f, d.top + d.dy / 2, ink, d.dx * 0.68f);
    }

    if (d.barre)
    {
        g.setColour (fingerColour (1));
        g.fillRoundedRectangle (*d.barre, d.radius);
        text ("1", d.barre->getCentreX(), d.barre->getCentreY(), juce::Colours::white, d.dx * 0.67f);
    }
    for (const auto& dot : d.dots)
    {
        g.setColour (fingerColour (dot.finger));
        g.fillEllipse (dot.centre.x - d.radius, dot.centre.y - d.radius, d.radius * 2, d.radius * 2);
        text (juce::String (dot.finger), dot.centre.x, dot.centre.y, juce::Colours::white, d.dx * 0.67f);
    }
}
} // namespace gc::gui
