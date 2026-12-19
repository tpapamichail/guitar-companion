#include "gc/gui/practice/PracticeWidgets.h"

namespace gc::gui::practice
{
namespace
{
/** Glyphs are designed in a 16 × 16 box and scaled into the area, centred. */
juce::Path fitted (juce::Path path, juce::Rectangle<float> area)
{
    path.applyTransform (juce::AffineTransform::scale (area.getWidth() / 16.0f, area.getHeight() / 16.0f)
                             .translated (area.getX(), area.getY()));
    return path;
}

juce::Path stroked (const juce::Path& outline, float thickness)
{
    juce::Path result;
    juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)
        .createStrokedPath (result, outline);
    return result;
}

juce::Rectangle<float> square (juce::Rectangle<float> area)
{
    const auto side = juce::jmin (area.getWidth(), area.getHeight());
    return area.withSizeKeepingCentre (side, side);
}
} // namespace

namespace glyphs
{
    juce::Path play (juce::Rectangle<float> area)
    {
        juce::Path p;
        p.addTriangle (3.5f, 1.5f, 3.5f, 14.5f, 14.5f, 8.0f);
        return fitted (p, square (area));
    }

    juce::Path pause (juce::Rectangle<float> area)
    {
        juce::Path p;
        p.addRoundedRectangle (3.0f, 1.5f, 3.6f, 13.0f, 1.0f);
        p.addRoundedRectangle (9.4f, 1.5f, 3.6f, 13.0f, 1.0f);
        return fitted (p, square (area));
    }

    juce::Path stop (juce::Rectangle<float> area)
    {
        juce::Path p;
        p.addRoundedRectangle (2.5f, 2.5f, 11.0f, 11.0f, 1.8f);
        return fitted (p, square (area));
    }

    juce::Path record (juce::Rectangle<float> area, bool filled)
    {
        juce::Path ring;
        ring.addEllipse (1.2f, 1.2f, 13.6f, 13.6f);
        auto p = stroked (ring, 1.6f);
        juce::Path dot;
        dot.addEllipse (4.0f, 4.0f, 8.0f, 8.0f);
        if (filled)
            p.addPath (dot);
        else
            p.addPath (stroked (dot, 1.2f));
        p.setUsingNonZeroWinding (true);
        return fitted (p, square (area));
    }

    juce::Path bookmark (juce::Rectangle<float> area)
    {
        juce::Path outline;
        outline.startNewSubPath (4.0f, 1.5f);
        outline.lineTo (12.0f, 1.5f);
        outline.lineTo (12.0f, 14.5f);
        outline.lineTo (8.0f, 11.0f);
        outline.lineTo (4.0f, 14.5f);
        outline.closeSubPath();
        return fitted (stroked (outline, 1.5f), square (area));
    }

    juce::Path clear (juce::Rectangle<float> area)
    {
        juce::Path ring;
        ring.addEllipse (1.2f, 1.2f, 13.6f, 13.6f);
        auto p = stroked (ring, 1.4f);
        juce::Path cross;
        cross.startNewSubPath (5.5f, 5.5f);
        cross.lineTo (10.5f, 10.5f);
        cross.startNewSubPath (10.5f, 5.5f);
        cross.lineTo (5.5f, 10.5f);
        p.addPath (stroked (cross, 1.5f));
        p.setUsingNonZeroWinding (true);
        return fitted (p, square (area));
    }

    juce::Path repeat (juce::Rectangle<float> area)
    {
        juce::Path lines;
        lines.startNewSubPath (2.0f, 9.0f);
        lines.lineTo (2.0f, 6.5f);
        lines.quadraticTo (2.0f, 4.0f, 4.5f, 4.0f);
        lines.lineTo (12.5f, 4.0f);
        lines.startNewSubPath (14.0f, 7.0f);
        lines.lineTo (14.0f, 9.5f);
        lines.quadraticTo (14.0f, 12.0f, 11.5f, 12.0f);
        lines.lineTo (3.5f, 12.0f);
        auto p = stroked (lines, 1.5f);
        p.addTriangle (11.0f, 1.5f, 11.0f, 6.5f, 14.5f, 4.0f);
        p.addTriangle (5.0f, 9.5f, 5.0f, 14.5f, 1.5f, 12.0f);
        p.setUsingNonZeroWinding (true);
        return fitted (p, square (area));
    }

    juce::Path pencil (juce::Rectangle<float> area)
    {
        juce::Path outline;
        outline.startNewSubPath (11.0f, 2.0f);
        outline.lineTo (14.0f, 5.0f);
        outline.lineTo (5.5f, 13.5f);
        outline.lineTo (2.0f, 14.0f);
        outline.lineTo (2.5f, 10.5f);
        outline.closeSubPath();
        return fitted (stroked (outline, 1.4f), square (area));
    }

    juce::Path trash (juce::Rectangle<float> area)
    {
        juce::Path outline;
        outline.startNewSubPath (1.5f, 3.5f);
        outline.lineTo (14.5f, 3.5f);
        outline.startNewSubPath (6.0f, 3.5f);
        outline.lineTo (6.0f, 1.5f);
        outline.lineTo (10.0f, 1.5f);
        outline.lineTo (10.0f, 3.5f);
        outline.startNewSubPath (3.0f, 3.5f);
        outline.lineTo (4.0f, 14.5f);
        outline.lineTo (12.0f, 14.5f);
        outline.lineTo (13.0f, 3.5f);
        outline.startNewSubPath (6.5f, 6.5f);
        outline.lineTo (6.5f, 11.5f);
        outline.startNewSubPath (9.5f, 6.5f);
        outline.lineTo (9.5f, 11.5f);
        return fitted (stroked (outline, 1.3f), square (area));
    }

    juce::Path chevron (juce::Rectangle<float> area, bool down)
    {
        juce::Path line;
        if (down)
        {
            line.startNewSubPath (3.0f, 5.5f);
            line.lineTo (8.0f, 10.5f);
            line.lineTo (13.0f, 5.5f);
        }
        else
        {
            line.startNewSubPath (5.5f, 3.0f);
            line.lineTo (10.5f, 8.0f);
            line.lineTo (5.5f, 13.0f);
        }
        return fitted (stroked (line, 2.2f), square (area));
    }

    juce::Path checkmark (juce::Rectangle<float> area)
    {
        juce::Path line;
        line.startNewSubPath (2.5f, 8.5f);
        line.lineTo (6.5f, 12.5f);
        line.lineTo (13.5f, 3.5f);
        return fitted (stroked (line, 2.0f), square (area));
    }

    juce::Path speaker (juce::Rectangle<float> area)
    {
        juce::Path p;
        p.startNewSubPath (1.0f, 5.5f);
        p.lineTo (4.0f, 5.5f);
        p.lineTo (8.0f, 2.0f);
        p.lineTo (8.0f, 14.0f);
        p.lineTo (4.0f, 10.5f);
        p.lineTo (1.0f, 10.5f);
        p.closeSubPath();
        juce::Path waves;
        waves.addCentredArc (8.0f, 8.0f, 3.5f, 3.5f, 0.0f, 0.75f, 2.39f, true);
        waves.addCentredArc (8.0f, 8.0f, 6.5f, 6.5f, 0.0f, 0.75f, 2.39f, true);
        p.addPath (stroked (waves, 1.3f));
        p.setUsingNonZeroWinding (true);
        return fitted (p, square (area));
    }

    juce::Path metronome (juce::Rectangle<float> area)
    {
        juce::Path body;
        body.startNewSubPath (6.0f, 1.5f);
        body.lineTo (10.0f, 1.5f);
        body.lineTo (13.5f, 14.5f);
        body.lineTo (2.5f, 14.5f);
        body.closeSubPath();
        auto p = stroked (body, 1.4f);
        juce::Path needle;
        needle.startNewSubPath (8.0f, 11.5f);
        needle.lineTo (12.5f, 3.5f);
        p.addPath (stroked (needle, 1.4f));
        p.setUsingNonZeroWinding (true);
        return fitted (p, square (area));
    }

    juce::Path sliders (juce::Rectangle<float> area)
    {
        juce::Path lines;
        for (auto y : { 3.0f, 8.0f, 13.0f })
        {
            lines.startNewSubPath (1.5f, y);
            lines.lineTo (14.5f, y);
        }
        auto p = stroked (lines, 1.3f);
        p.addEllipse (8.5f, 1.0f, 4.0f, 4.0f);
        p.addEllipse (3.0f, 6.0f, 4.0f, 4.0f);
        p.addEllipse (9.5f, 11.0f, 4.0f, 4.0f);
        p.setUsingNonZeroWinding (true);
        return fitted (p, square (area));
    }

    juce::Path note (juce::Rectangle<float> area)
    {
        juce::Path p;
        p.addEllipse (1.5f, 10.5f, 5.0f, 4.0f);
        p.addEllipse (9.5f, 9.0f, 5.0f, 4.0f);
        juce::Path stems;
        stems.startNewSubPath (6.0f, 12.5f);
        stems.lineTo (6.0f, 3.0f);
        stems.lineTo (14.0f, 1.5f);
        stems.lineTo (14.0f, 11.0f);
        p.addPath (stroked (stems, 1.4f));
        p.setUsingNonZeroWinding (true);
        return fitted (p, square (area));
    }

    juce::Path microphone (juce::Rectangle<float> area)
    {
        juce::Path p;
        p.addRoundedRectangle (5.0f, 1.0f, 6.0f, 9.0f, 3.0f);
        juce::Path stand;
        stand.addCentredArc (8.0f, 7.0f, 4.5f, 4.5f, 0.0f, 1.75f, 4.53f, true);
        stand.startNewSubPath (8.0f, 11.5f);
        stand.lineTo (8.0f, 14.5f);
        p.addPath (stroked (stand, 1.3f));
        p.setUsingNonZeroWinding (true);
        return fitted (p, square (area));
    }

    juce::Path dial (juce::Rectangle<float> area)
    {
        juce::Path ring;
        ring.addEllipse (2.0f, 2.0f, 12.0f, 12.0f);
        auto p = stroked (ring, 1.3f);
        juce::Path tick;
        tick.startNewSubPath (8.0f, 8.0f);
        tick.lineTo (5.0f, 4.5f);
        p.addPath (stroked (tick, 1.4f));
        p.setUsingNonZeroWinding (true);
        return fitted (p, square (area));
    }
} // namespace glyphs

juce::Colour orange() { return juce::Colour (0xffff9f0a); }
juce::Colour yellow() { return juce::Colour (0xffffd60a); }
juce::Colour red() { return juce::Colour (0xffff453a); }

IconButton::IconButton (const juce::String& componentID, Glyph g) : juce::Button (componentID), glyph (std::move (g))
{
    setComponentID (componentID);
    setButtonText ({}); // Button's constructor uses the name as text
}

void IconButton::setTooltip (const juce::String& newTooltip)
{
    const auto previous = getTooltip();
    juce::Button::setTooltip (newTooltip);
    if (getButtonText().isEmpty() && (getTitle().isEmpty() || getTitle() == previous))
        setTitle (newTooltip);
}

void IconButton::setGlyph (Glyph g)
{
    glyph = std::move (g);
    repaint();
}

void IconButton::setBordered (bool bordered)
{
    isBordered = bordered;
    repaint();
}

void IconButton::setTint (ThemeColourIds colourId)
{
    tint = colourId;
    repaint();
}

void IconButton::setFixedTint (std::optional<juce::Colour> colour)
{
    if (colour == fixedTint)
        return;
    fixedTint = colour;
    repaint();
}

void IconButton::setGlyphTrailing (bool trailing)
{
    glyphTrailing = trailing;
    repaint();
}

void IconButton::setGlyphSize (float size)
{
    glyphSize = size;
    repaint();
}

void IconButton::setFont (juce::Font f)
{
    font = f;
    repaint();
}

int IconButton::idealWidth() const
{
    const auto label = getButtonText();
    const auto padding = isBordered ? 20 : 8;
    const auto glyphWidth = glyph ? static_cast<int> (std::ceil (glyphSize)) : 0;
    const auto gap = glyph && label.isNotEmpty() ? 5 : 0;
    return padding + glyphWidth + gap + textWidth (font, label);
}

void IconButton::paintButton (juce::Graphics& g, bool isMouseOverButton, bool isButtonDown)
{
    if (isBordered)
        getLookAndFeel().drawButtonBackground (g, *this, findColour (juce::TextButton::buttonColourId), isMouseOverButton,
                                               isButtonDown);

    auto colour = fixedTint.value_or (Theme::colour (*this, tint));
    if (! isEnabled())
        colour = colour.withMultipliedAlpha (0.4f);
    else if (isButtonDown && ! isBordered)
        colour = colour.withMultipliedAlpha (0.6f);
    g.setColour (colour);

    const auto label = getButtonText();
    const auto glyphWidth = glyph ? glyphSize : 0.0f;
    const auto gap = glyph && label.isNotEmpty() ? 5.0f : 0.0f;
    const auto contentWidth = glyphWidth + gap + static_cast<float> (textWidth (font, label));
    auto content = getLocalBounds().toFloat().withSizeKeepingCentre (contentWidth, static_cast<float> (getHeight()));
    if (glyph)
    {
        const auto slot = glyphTrailing ? content.removeFromRight (glyphWidth) : content.removeFromLeft (glyphWidth);
        g.fillPath (glyph (slot.withSizeKeepingCentre (glyphSize, glyphSize)));
        if (glyphTrailing)
            content.removeFromRight (gap);
        else
            content.removeFromLeft (gap);
    }
    if (label.isNotEmpty())
    {
        g.setFont (font);
        g.drawText (label, content.expanded (2.0f, 0.0f), juce::Justification::centred, false);
    }
}

int textWidth (const juce::Font& font, const juce::String& text)
{
    return text.isEmpty() ? 0 : static_cast<int> (std::ceil (juce::GlyphArrangement::getStringWidth (font, text)));
}
} // namespace gc::gui::practice
