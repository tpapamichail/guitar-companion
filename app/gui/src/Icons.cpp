#include "gc/gui/Icons.h"

namespace gc::gui
{
namespace
{
    /** Maps a point in a 20 × 20 design box into `r` (keeping the aspect ratio). */
    struct Box
    {
        juce::Rectangle<float> r;
        float s;
        float ox, oy;
        explicit Box (juce::Rectangle<float> area)
            : r (area), s (juce::jmin (area.getWidth(), area.getHeight()) / 20.0f),
              ox (area.getCentreX() - 10.0f * s), oy (area.getCentreY() - 10.0f * s)
        {
        }
        juce::Point<float> p (float x, float y) const { return { ox + x * s, oy + y * s }; }
        float l (float v) const { return v * s; }
    };

    juce::PathStrokeType stroke (float width)
    {
        return juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    }

    juce::Path star (const Box& b)
    {
        juce::Path path;
        path.addStar (b.p (10.0f, 10.6f), 5, b.l (3.9f), b.l (8.6f), 0.0f);
        return path;
    }

    /** "guitars": a V, a solid-body and an acoustic guitar side by side. */
    void guitars (juce::Path& path, const Box& b)
    {
        // Flying V.
        path.startNewSubPath (b.p (3.6f, 1.2f));
        path.lineTo (b.p (3.6f, 10.0f));
        path.startNewSubPath (b.p (3.6f, 9.6f));
        path.lineTo (b.p (0.9f, 18.6f));
        path.lineTo (b.p (2.4f, 18.6f));
        path.lineTo (b.p (3.6f, 15.6f));
        path.lineTo (b.p (4.8f, 18.6f));
        path.lineTo (b.p (6.3f, 18.6f));
        path.closeSubPath();
        // Solid body with a cutaway.
        path.startNewSubPath (b.p (10.0f, 1.2f));
        path.lineTo (b.p (10.0f, 10.6f));
        path.startNewSubPath (b.p (8.4f, 10.2f));
        path.cubicTo (b.p (6.6f, 10.6f), b.p (6.8f, 13.6f), b.p (7.6f, 14.6f));
        path.cubicTo (b.p (6.4f, 16.2f), b.p (7.4f, 18.8f), b.p (10.0f, 18.8f));
        path.cubicTo (b.p (12.6f, 18.8f), b.p (13.6f, 16.2f), b.p (12.4f, 14.6f));
        path.cubicTo (b.p (13.2f, 13.6f), b.p (13.4f, 10.6f), b.p (11.6f, 10.2f));
        path.closeSubPath();
        // Acoustic: two bouts and a sound hole.
        path.startNewSubPath (b.p (16.4f, 1.2f));
        path.lineTo (b.p (16.4f, 9.4f));
        path.addEllipse (b.p (14.6f, 9.0f).x, b.p (14.6f, 9.0f).y, b.l (3.6f), b.l (4.2f));
        path.addEllipse (b.p (13.9f, 12.0f).x, b.p (13.9f, 12.0f).y, b.l (5.0f), b.l (6.8f));
    }
} // namespace

void drawIcon (juce::Graphics& g, Icon icon, juce::Rectangle<float> area, float lineWidth)
{
    const Box b (area);
    const auto w = lineWidth;
    juce::Path path;
    switch (icon)
    {
        case Icon::musicNoteHouse:
            path.startNewSubPath (b.p (2.0f, 9.0f));
            path.lineTo (b.p (10.0f, 2.2f));
            path.lineTo (b.p (18.0f, 9.0f));
            path.startNewSubPath (b.p (4.2f, 7.4f));
            path.lineTo (b.p (4.2f, 17.6f));
            path.lineTo (b.p (15.8f, 17.6f));
            path.lineTo (b.p (15.8f, 7.4f));
            g.strokePath (path, stroke (w));
            path.clear();
            path.addEllipse (b.p (7.0f, 12.6f).x, b.p (7.0f, 12.6f).y, b.l (2.8f), b.l (2.3f));
            g.fillPath (path);
            path.clear();
            path.startNewSubPath (b.p (9.6f, 13.6f));
            path.lineTo (b.p (9.6f, 8.2f));
            path.lineTo (b.p (12.4f, 9.2f));
            g.strokePath (path, stroke (w * 0.9f));
            return;
        case Icon::star: g.strokePath (star (b), stroke (w)); return;
        case Icon::starFill: g.fillPath (star (b)); return;
        case Icon::clock:
            path.addEllipse (juce::Rectangle<float> (b.l (16.0f), b.l (16.0f)).withCentre (b.p (10.0f, 10.0f)));
            path.startNewSubPath (b.p (10.0f, 5.0f));
            path.lineTo (b.p (10.0f, 10.0f));
            path.lineTo (b.p (13.4f, 12.2f));
            g.strokePath (path, stroke (w));
            return;
        case Icon::chartBar:
            for (auto [x, top] : { std::pair { 2.5f, 9.0f }, std::pair { 8.0f, 5.0f }, std::pair { 13.5f, 2.5f } })
                path.addRoundedRectangle (b.p (x, top).x, b.p (x, top).y, b.l (4.0f), b.l (17.0f - top), b.l (1.0f));
            g.strokePath (path, stroke (w));
            return;
        case Icon::person:
            path.addEllipse (juce::Rectangle<float> (b.l (6.4f), b.l (6.4f)).withCentre (b.p (10.0f, 6.0f)));
            path.startNewSubPath (b.p (3.0f, 17.6f));
            path.cubicTo (b.p (3.2f, 13.6f), b.p (6.2f, 11.6f), b.p (10.0f, 11.6f));
            path.cubicTo (b.p (13.8f, 11.6f), b.p (16.8f, 13.6f), b.p (17.0f, 17.6f));
            path.closeSubPath();
            g.strokePath (path, stroke (w));
            return;
        case Icon::squareAndArrowDown:
            path.startNewSubPath (b.p (6.6f, 7.0f));
            path.lineTo (b.p (4.0f, 7.0f));
            path.lineTo (b.p (4.0f, 18.0f));
            path.lineTo (b.p (16.0f, 18.0f));
            path.lineTo (b.p (16.0f, 7.0f));
            path.lineTo (b.p (13.4f, 7.0f));
            path.startNewSubPath (b.p (10.0f, 1.8f));
            path.lineTo (b.p (10.0f, 12.6f));
            path.startNewSubPath (b.p (7.0f, 9.8f));
            path.lineTo (b.p (10.0f, 12.8f));
            path.lineTo (b.p (13.0f, 9.8f));
            g.strokePath (path, stroke (w));
            return;
        case Icon::link:
        {
            juce::Path a, c;
            a.addRoundedRectangle (b.p (1.5f, 7.2f).x, b.p (1.5f, 7.2f).y, b.l (10.5f), b.l (5.6f), b.l (2.8f));
            c.addRoundedRectangle (b.p (8.0f, 7.2f).x, b.p (8.0f, 7.2f).y, b.l (10.5f), b.l (5.6f), b.l (2.8f));
            const auto rotate = juce::AffineTransform::rotation (-juce::MathConstants<float>::pi / 4.0f, b.p (10, 10).x, b.p (10, 10).y);
            a.applyTransform (rotate);
            c.applyTransform (rotate);
            g.strokePath (a, stroke (w));
            g.strokePath (c, stroke (w));
            return;
        }
        case Icon::sidebarLeft:
            path.addRoundedRectangle (b.p (1.5f, 3.5f).x, b.p (1.5f, 3.5f).y, b.l (17.0f), b.l (13.0f), b.l (2.6f));
            path.startNewSubPath (b.p (7.2f, 3.5f));
            path.lineTo (b.p (7.2f, 16.5f));
            g.strokePath (path, stroke (w));
            path.clear();
            for (auto y : { 6.6f, 8.8f, 11.0f })
            {
                path.startNewSubPath (b.p (3.6f, y));
                path.lineTo (b.p (5.2f, y));
            }
            g.strokePath (path, stroke (w * 0.9f));
            return;
        case Icon::arrowUpArrowDown:
            path.startNewSubPath (b.p (6.5f, 16.5f));
            path.lineTo (b.p (6.5f, 3.0f));
            path.startNewSubPath (b.p (2.8f, 6.7f));
            path.lineTo (b.p (6.5f, 3.0f));
            path.lineTo (b.p (10.2f, 6.7f));
            path.startNewSubPath (b.p (13.5f, 3.5f));
            path.lineTo (b.p (13.5f, 17.0f));
            path.startNewSubPath (b.p (9.8f, 13.3f));
            path.lineTo (b.p (13.5f, 17.0f));
            path.lineTo (b.p (17.2f, 13.3f));
            g.strokePath (path, stroke (w));
            return;
        case Icon::chevronDown:
            path.startNewSubPath (b.p (4.0f, 7.5f));
            path.lineTo (b.p (10.0f, 13.0f));
            path.lineTo (b.p (16.0f, 7.5f));
            g.strokePath (path, stroke (w));
            return;
        case Icon::magnifyingGlass:
            path.addEllipse (juce::Rectangle<float> (b.l (11.0f), b.l (11.0f)).withCentre (b.p (8.5f, 8.5f)));
            path.startNewSubPath (b.p (12.6f, 12.6f));
            path.lineTo (b.p (17.5f, 17.5f));
            g.strokePath (path, stroke (w));
            return;
        case Icon::stack3d:
        {
            // The top layer filled, the two below as chevrons.
            path.startNewSubPath (b.p (10.0f, 2.0f));
            path.lineTo (b.p (18.0f, 5.8f));
            path.lineTo (b.p (10.0f, 9.6f));
            path.lineTo (b.p (2.0f, 5.8f));
            path.closeSubPath();
            g.fillPath (path);
            juce::Path lower;
            for (auto y : { 10.2f, 14.2f })
            {
                lower.startNewSubPath (b.p (2.6f, y));
                lower.lineTo (b.p (10.0f, y + 3.5f));
                lower.lineTo (b.p (17.4f, y));
            }
            g.strokePath (lower, stroke (juce::jmax (w, b.l (2.0f))));
            return;
        }
        case Icon::musicNote:
            path.addEllipse (b.p (3.5f, 13.0f).x, b.p (3.5f, 13.0f).y, b.l (6.6f), b.l (5.0f));
            g.fillPath (path);
            path.clear();
            path.startNewSubPath (b.p (9.4f, 15.6f));
            path.lineTo (b.p (9.4f, 2.0f));
            g.strokePath (path, stroke (w * 1.3f));
            path.clear();
            // The filled flag.
            path.startNewSubPath (b.p (8.8f, 1.6f));
            path.lineTo (b.p (15.8f, 0.4f));
            path.lineTo (b.p (15.8f, 4.6f));
            path.lineTo (b.p (8.8f, 5.8f));
            path.closeSubPath();
            g.fillPath (path);
            return;
        case Icon::guitars:
            guitars (path, b);
            g.strokePath (path, stroke (w));
            return;
    }
}
} // namespace gc::gui
