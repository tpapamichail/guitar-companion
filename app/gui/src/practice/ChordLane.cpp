#include "gc/gui/practice/ChordLane.h"
#include "gc/gui/Typography.h"

#include "gc/gui/Theme.h"
#include "gc/gui/practice/PracticeFormat.h"
#include "gc/gui/practice/PracticeWidgets.h"
#include "gc/support/Localization.h"

namespace gc::gui
{
ChordLane::ChordLane (app::AppController& controller) : app (controller)
{
    setComponentID ("chordLane");
    setTooltip (gc::tr ("≈ indicates an uncertain chord. Click to jump."));
}

bool ChordLane::showsProgress() const { return ! app.analysis() && app.analysisInProgress(); }

void ChordLane::mouseUp (const juce::MouseEvent& event)
{
    const auto& analysis = app.analysis();
    if (! analysis)
        return;
    const auto duration = juce::jmax (app.engine().duration(), 0.001);
    const auto time = static_cast<double> (event.position.x) / juce::jmax (1.0, static_cast<double> (getWidth())) * duration;
    if (const auto segment = analysis->chord (time))
        app.seek (segment->start);
}

void ChordLane::paint (juce::Graphics& g)
{
    const auto& analysis = app.analysis();
    if (! analysis)
    {
        if (! showsProgress())
            return;
        // ProgressView + caption.
        auto area = getLocalBounds().toFloat();
        const auto spinner = area.removeFromLeft (16.0f).withSizeKeepingCentre (12.0f, 12.0f);
        g.setColour (Theme::colour (*this, secondaryTextColourId));
        juce::Path arc;
        arc.addCentredArc (spinner.getCentreX(), spinner.getCentreY(), 5.5f, 5.5f, 0.0f, 0.0f, 4.7f, true);
        g.strokePath (arc, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        area.removeFromLeft (6.0f);
        g.setFont (Typography::font (TextStyle::caption));
        g.drawText (gc::tr ("Analysing tempo, key and chords…"), area, juce::Justification::centredLeft, true);
        return;
    }

    const auto duration = juce::jmax (app.engine().duration(), 0.001);
    const auto width = static_cast<float> (getWidth());
    const auto height = static_cast<float> (getHeight());
    const auto accent = Theme::colour (*this, accentColourId);
    const auto text = Theme::colour (*this, primaryTextColourId);
    const auto transposition = app.transposition();
    const juce::Font regular (Typography::font (TextStyle::body, FontWeight::semibold));
    const juce::Font small (Typography::font (8.0f, FontWeight::semibold));

    for (const auto& segment : analysis->chords)
    {
        if (! segment.chord)
            continue;
        const juce::Rectangle<float> rect (width * static_cast<float> (segment.start / duration), 2.0f,
                                           juce::jmax (1.0f, width * static_cast<float> ((segment.end - segment.start) / duration) - 1.0f),
                                           height - 4.0f);
        const auto alpha = static_cast<float> (0.25 + 0.55 * segment.confidence);
        g.setColour (accent.withAlpha (alpha * 0.45f));
        g.fillRoundedRectangle (rect, 3.0f);

        const auto name = practice::chordLabel (segment, transposition);
        auto font = regular;
        // Narrow segment: try a smaller size before giving up on the name.
        if (static_cast<float> (practice::textWidth (font, name)) + 4.0f > rect.getWidth())
            font = small;
        if (static_cast<float> (practice::textWidth (font, name)) + 2.0f <= rect.getWidth())
        {
            g.setFont (font);
            g.setColour (text);
            g.drawText (name, rect, juce::Justification::centred, false);
        }
    }
}
} // namespace gc::gui
