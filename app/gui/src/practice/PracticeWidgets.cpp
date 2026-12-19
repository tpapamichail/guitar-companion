#include "gc/gui/practice/PracticeWidgets.h"
#include "gc/gui/Typography.h"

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
    juce::Path share (juce::Rectangle<float> area)
    {
        // An open box with an arrow out of its top.
        juce::Path box;
        box.startNewSubPath (5.0f, 6.0f);
        box.lineTo (3.2f, 6.0f);
        box.lineTo (3.2f, 15.0f);
        box.lineTo (12.8f, 15.0f);
        box.lineTo (12.8f, 6.0f);
        box.lineTo (11.0f, 6.0f);
        juce::Path arrow;
        arrow.startNewSubPath (8.0f, 10.0f);
        arrow.lineTo (8.0f, 1.0f);
        arrow.startNewSubPath (5.2f, 3.6f);
        arrow.lineTo (8.0f, 0.9f);
        arrow.lineTo (10.8f, 3.6f);
        auto p = stroked (box, 1.3f);
        p.addPath (stroked (arrow, 1.3f));
        p.setUsingNonZeroWinding (true);
        return fitted (p, square (area));
    }

    juce::Path ellipsisCircle (juce::Rectangle<float> area)
    {
        juce::Path ring;
        ring.addEllipse (1.2f, 1.2f, 13.6f, 13.6f);
        auto p = stroked (ring, 1.2f);
        for (auto x : { 4.9f, 8.0f, 11.1f })
            p.addEllipse (x - 0.95f, 7.05f, 1.9f, 1.9f);
        p.setUsingNonZeroWinding (true);
        return fitted (p, square (area));
    }

    juce::Path expand (juce::Rectangle<float> area)
    {
        // Two arrows pointing out to the top-left and bottom-right corners.
        juce::Path lines;
        lines.startNewSubPath (2.0f, 2.0f);
        lines.lineTo (6.5f, 6.5f);
        lines.startNewSubPath (2.0f, 6.8f);
        lines.lineTo (2.0f, 2.0f);
        lines.lineTo (6.8f, 2.0f);
        lines.startNewSubPath (14.0f, 14.0f);
        lines.lineTo (9.5f, 9.5f);
        lines.startNewSubPath (14.0f, 9.2f);
        lines.lineTo (14.0f, 14.0f);
        lines.lineTo (9.2f, 14.0f);
        return fitted (stroked (lines, 1.3f), square (area));
    }

    juce::Path sidebar (juce::Rectangle<float> area)
    {
        juce::Path frame;
        frame.addRoundedRectangle (1.0f, 2.5f, 14.0f, 11.0f, 2.2f);
        juce::Path divider;
        divider.startNewSubPath (6.0f, 2.5f);
        divider.lineTo (6.0f, 13.5f);
        auto p = stroked (frame, 1.2f);
        p.addPath (stroked (divider, 1.2f));
        p.setUsingNonZeroWinding (true);
        return fitted (p, square (area));
    }

    juce::Path notes (juce::Rectangle<float> area)
    {
        // Three quarter notes, the middle one raised.
        juce::Path p;
        juce::Path stems;
        const float xs[] = { 1.0f, 6.0f, 11.0f };
        const float ys[] = { 11.5f, 9.5f, 11.5f };
        for (int i = 0; i < 3; ++i)
        {
            p.addEllipse (xs[i], ys[i], 3.6f, 2.8f);
            stems.startNewSubPath (xs[i] + 3.2f, ys[i] + 1.2f);
            stems.lineTo (xs[i] + 3.2f, ys[i] - 8.0f);
        }
        p.addPath (stroked (stems, 1.1f));
        p.setUsingNonZeroWinding (true);
        return fitted (p, square (area));
    }

    juce::Path wand (juce::Rectangle<float> area)
    {
        juce::Path stick;
        stick.startNewSubPath (2.0f, 14.0f);
        stick.lineTo (10.0f, 6.0f);
        auto p = stroked (stick, 1.5f);
        // Sparkles: four-pointed stars around the tip.
        const auto sparkle = [&p] (float cx, float cy, float r) {
            juce::Path s;
            s.addStar ({ cx, cy }, 4, r * 0.3f, r);
            p.addPath (s);
        };
        sparkle (12.5f, 3.5f, 3.0f);
        sparkle (6.0f, 3.0f, 1.8f);
        sparkle (13.0f, 10.0f, 1.8f);
        p.setUsingNonZeroWinding (true);
        return fitted (p, square (area));
    }

    juce::Path mixerSliders (juce::Rectangle<float> area)
    {
        juce::Path lines;
        const float knobs[] = { 5.0f, 10.5f, 7.0f };
        for (int i = 0; i < 3; ++i)
        {
            const auto x = 3.0f + 5.0f * static_cast<float> (i);
            lines.startNewSubPath (x, 1.0f);
            lines.lineTo (x, knobs[i] - 1.8f);
            lines.startNewSubPath (x, knobs[i] + 1.8f);
            lines.lineTo (x, 15.0f);
        }
        auto p = stroked (lines, 1.2f);
        for (int i = 0; i < 3; ++i)
        {
            juce::Path knob;
            knob.addEllipse (1.4f + 5.0f * static_cast<float> (i), knobs[i] - 1.6f, 3.2f, 3.2f);
            p.addPath (stroked (knob, 1.1f));
        }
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

namespace
{
    constexpr float chevronWidth = 8.0f;
    constexpr float badgeSize = 16.0f;

    /** The extra width a menu indicator needs after the content. */
    int indicatorWidth (IconButton::MenuIndicator indicator)
    {
        switch (indicator)
        {
            case IconButton::MenuIndicator::none: return 0;
            case IconButton::MenuIndicator::chevron: return static_cast<int> (chevronWidth) + 4;
            // The badge replaces the right padding: 6 gap + 16 badge + 3 inset.
            case IconButton::MenuIndicator::badge: return static_cast<int> (badgeSize) + 9;
        }
        return 0;
    }

    juce::Path smallChevron (juce::Rectangle<float> r, float lineWidth)
    {
        juce::Path p;
        const auto cx = r.getCentreX(), cy = r.getCentreY();
        const auto w = r.getWidth() * 0.5f, h = w * 0.55f;
        p.startNewSubPath (cx - w, cy - h * 0.5f);
        p.lineTo (cx, cy + h * 0.5f);
        p.lineTo (cx + w, cy - h * 0.5f);
        return stroked (p, lineWidth);
    }
} // namespace

int IconButton::idealWidth() const
{
    const auto label = getButtonText();
    const auto padding = isBordered ? 20 : 8;
    const auto glyphWidth = glyph ? static_cast<int> (std::ceil (glyphSize)) : 0;
    const auto gap = glyph && label.isNotEmpty() ? 5 : 0;
    const auto badgeReplacesPadding = indicator == MenuIndicator::badge ? -padding / 2 : 0;
    return padding + glyphWidth + gap + textWidth (font, label) + indicatorWidth (indicator) + badgeReplacesPadding;
}

void IconButton::paintButton (juce::Graphics& g, bool isMouseOverButton, bool isButtonDown)
{
    if (isBordered)
        getLookAndFeel().drawButtonBackground (g, *this, findColour (juce::TextButton::buttonColourId), isMouseOverButton,
                                               isButtonDown);

    // A bordered toggle that is on (`.toggleStyle(.button)`) fills with the
    // tint; its content turns white.
    const auto onTint = isBordered && getToggleState();
    auto colour = onTint ? Theme::colour (*this, onAccentTextColourId) : fixedTint.value_or (Theme::colour (*this, tint));
    if (! isEnabled())
        colour = colour.withMultipliedAlpha (0.4f);
    else if (isButtonDown && ! isBordered)
        colour = colour.withMultipliedAlpha (0.6f);
    g.setColour (colour);

    auto area = getLocalBounds().toFloat();
    if (indicator == MenuIndicator::badge)
    {
        const auto badge = juce::Rectangle<float> (badgeSize, badgeSize)
                               .withCentre ({ area.getRight() - 3.0f - badgeSize * 0.5f, area.getCentreY() });
        g.setColour (Theme::colour (*this, accentColourId).withMultipliedAlpha (isEnabled() ? 1.0f : 0.5f));
        g.fillRoundedRectangle (badge, 4.0f);
        g.setColour (Theme::colour (*this, onAccentTextColourId));
        g.fillPath (smallChevron (badge.withSizeKeepingCentre (7.0f, 7.0f), 1.6f));
        g.setColour (colour);
        area.removeFromRight (badgeSize + 6.0f);
        area.removeFromLeft (isBordered ? 4.0f : 0.0f);
    }

    const auto label = getButtonText();
    const auto glyphWidth = glyph ? glyphSize : 0.0f;
    const auto gap = glyph && label.isNotEmpty() ? 5.0f : 0.0f;
    const auto chevron = indicator == MenuIndicator::chevron ? chevronWidth + 4.0f : 0.0f;
    const auto contentWidth = glyphWidth + gap + static_cast<float> (textWidth (font, label)) + chevron;
    // Pull-downs keep their label at the leading edge when they are wider than it.
    auto content = indicator == MenuIndicator::badge
                       ? area.withTrimmedLeft (isBordered ? 6.0f : 0.0f).withWidth (juce::jmin (contentWidth, area.getWidth()))
                       : area.withSizeKeepingCentre (juce::jmin (contentWidth, area.getWidth()), static_cast<float> (getHeight()));
    if (chevron > 0.0f)
    {
        const auto slot = content.removeFromRight (chevronWidth);
        g.fillPath (smallChevron (slot.withSizeKeepingCentre (chevronWidth, chevronWidth), 1.4f));
        content.removeFromRight (4.0f);
    }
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

void IconButton::setMenuIndicator (MenuIndicator newIndicator)
{
    indicator = newIndicator;
    repaint();
}

namespace
{
    /** One half of the stepper: a chevron, darker while pressed. */
    class StepperArrow final : public juce::Button
    {
    public:
        StepperArrow (const juce::String& id, bool pointsUp) : juce::Button (id), up (pointsUp)
        {
            setComponentID (id);
            setButtonText ({});
        }

        void paintButton (juce::Graphics& g, bool, bool isButtonDown) override
        {
            if (isButtonDown)
            {
                g.setColour (Theme::colour (*this, primaryTextColourId).withAlpha (0.12f));
                g.fillRect (getLocalBounds());
            }
            auto colour = Theme::colour (*this, primaryTextColourId);
            if (! isEnabled())
                colour = colour.withMultipliedAlpha (0.3f);
            g.setColour (colour);
            const auto r = getLocalBounds().toFloat();
            const auto c = juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ r.getCentreX(), up ? r.getBottom() - 4.5f : r.getY() + 4.5f });
            juce::Path p;
            const auto dy = up ? -1.0f : 1.0f;
            p.startNewSubPath (c.getX(), c.getCentreY() - dy * 1.5f);
            p.lineTo (c.getCentreX(), c.getCentreY() + dy * 1.5f);
            p.lineTo (c.getRight(), c.getCentreY() - dy * 1.5f);
            g.fillPath (stroked (p, 1.3f));
        }

    private:
        bool up;
    };
} // namespace

Stepper::Stepper (const juce::String& idPrefix)
    : up (std::make_unique<StepperArrow> (idPrefix + "Up", true)), down (std::make_unique<StepperArrow> (idPrefix + "Down", false))
{
    up->onClick = [this] {
        if (onStep)
            onStep (1);
    };
    down->onClick = [this] {
        if (onStep)
            onStep (-1);
    };
    addAndMakeVisible (*up);
    addAndMakeVisible (*down);
    setSize (preferredWidth, preferredHeight);
}

void Stepper::paint (juce::Graphics& g)
{
    // The capsule of a bordered macOS control, white in light mode.
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (Theme::colour (*this, controlBackgroundColourId));
    g.fillRoundedRectangle (bounds, 4.5f);
    g.setColour (Theme::colour (*this, controlBorderColourId));
    g.drawRoundedRectangle (bounds, 4.5f, 0.75f);
}

void Stepper::resized()
{
    auto bounds = getLocalBounds();
    up->setBounds (bounds.removeFromTop (getHeight() / 2));
    down->setBounds (bounds);
}

// MARK: - ChoiceButton

ChoiceButton::ChoiceButton (const juce::String& componentID)
    : juce::Button ({}), labelFont (Typography::font (TextStyle::body, FontWeight::semibold))
{
    setComponentID (componentID);
}

void ChoiceButton::setFont (const juce::Font& newFont)
{
    labelFont = newFont;
    repaint();
}

void ChoiceButton::paintButton (juce::Graphics& g, bool isMouseOverButton, bool isButtonDown)
{
    const auto selected = getToggleState();
    auto fill = selected ? Theme::colour (*this, accentColourId).withAlpha (0.18f) : Theme::secondary (*this, 0.09f);
    if (isButtonDown)
        fill = fill.withMultipliedAlpha (1.6f);
    else if (isMouseOverButton)
        fill = fill.withMultipliedAlpha (1.3f);
    g.setColour (fill);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);

    g.setColour (Theme::colour (*this, selected ? inkColourId : primaryTextColourId));
    g.setFont (labelFont);
    const auto text = getButtonText();
    const auto glyph = selected ? 14 + 6 : 0;
    const auto width = juce::jmin (getWidth() - 8, glyph + textWidth (labelFont, text));
    auto content = getLocalBounds().withSizeKeepingCentre (width, getHeight());
    if (selected)
        g.fillPath (glyphs::checkmark (content.removeFromLeft (14).withSizeKeepingCentre (12, 12).toFloat()));
    content.removeFromLeft (selected ? 6 : 0);
    g.drawFittedText (text, content, juce::Justification::centred, 1, 0.8f);
}

int textWidth (const juce::Font& font, const juce::String& text)
{
    return text.isEmpty() ? 0 : static_cast<int> (std::ceil (juce::GlyphArrangement::getStringWidth (font, text)));
}
} // namespace gc::gui::practice
