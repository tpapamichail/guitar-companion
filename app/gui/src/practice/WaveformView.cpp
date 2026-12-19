#include "gc/gui/practice/WaveformView.h"

#include "gc/gui/Theme.h"
#include "gc/gui/practice/PracticeFormat.h"
#include "gc/library/TimeFormatting.h"
#include "gc/support/Localization.h"

namespace gc::gui
{
WaveformView::WaveformView (app::AppController& controller) : app (controller)
{
    setComponentID ("waveform");
    setTooltip (gc::tr ("Drag a range to loop. Drag either handle to adjust it."));
    setTitle (gc::tr ("Waveform. Click to seek, drag to set a loop."));
    setMouseCursor (juce::MouseCursor::IBeamCursor);
    addChildComponent (loopStart);
    addChildComponent (loopEnd);
    updateLoopElements();
    app.addListener (this);
    gc::Localization::shared().addListener (this);
}

WaveformView::~WaveformView()
{
    gc::Localization::shared().removeListener (this);
    app.removeListener (this);
}

namespace
{
juce::String clockText (double seconds) { return juce::String::fromUTF8 (TimeFormatting::clock (seconds).c_str()); }
} // namespace

std::unique_ptr<juce::AccessibilityHandler> WaveformView::createAccessibilityHandler()
{
    return accessibility::valueHandler (*this, juce::AccessibilityRole::group, [this] {
        auto text = gc::tr ("{1} of {2}", clockText (app.currentTime()), clockText (duration()));
        if (const auto& loop = app.loop())
            text << ", " << gc::tr ("loop {1} – {2}", clockText (loop->start()), clockText (loop->end()));
        return text;
    });
}

void WaveformView::appControllerChanged() { updateLoopElements(); }

void WaveformView::languageChanged()
{
    setTitle (gc::tr ("Waveform. Click to seek, drag to set a loop."));
    setTooltip (gc::tr ("Drag a range to loop. Drag either handle to adjust it."));
    updateLoopElements();
}

void WaveformView::resized() { updateLoopElements(); }

void WaveformView::updateLoopElements()
{
    const auto& loop = app.loop();
    const auto length = duration();
    for (auto* element : { &loopStart, &loopEnd })
    {
        const bool isStart = element == &loopStart;
        element->setVisible (loop.has_value() && length > 0);
        if (! loop || length <= 0)
            continue;
        element->setTitle (isStart ? gc::tr ("Loop start") : gc::tr ("Loop end"));
        const auto time = isStart ? loop->start() : loop->end();
        const auto edge = static_cast<int> (std::round (getWidth() * time / length));
        element->setBounds (juce::Rectangle<int> (12, getHeight()).withCentre ({ edge, getHeight() / 2 }));
        if (juce::exactlyEqual (length, rangeDuration) && element->hasRange())
            continue;
        // Moving a handle keeps the other edge (as dragging it does).
        accessibility::Element::Range range;
        range.minimum = 0;
        range.maximum = length;
        range.interval = 0.1;
        range.get = [this, isStart] {
            const auto& current = app.loop();
            return current ? (isStart ? current->start() : current->end()) : 0.0;
        };
        range.set = [this, isStart] (double value) {
            const auto& current = app.loop();
            if (! current)
                return;
            if (const auto moved = isStart ? LoopRegion::make (value, current->end()) : LoopRegion::make (current->start(), value))
                app.setLoop (moved);
        };
        range.text = [] (double value) { return clockText (value); };
        element->setRange (range);
    }
    if (length > 0 && loop)
        rangeDuration = length;
}

double WaveformView::duration() const { return app.engine().duration(); }

std::optional<LoopRegion> WaveformView::displayedRegion() const { return dragging ? dragging : app.loop(); }

void WaveformView::mouseDown (const juce::MouseEvent& event)
{
    // DragGesture(minimumDistance: 0) reports the press as its first change.
    mouseDrag (event);
}

void WaveformView::mouseDrag (const juce::MouseEvent& event)
{
    const auto width = static_cast<double> (getWidth());
    dragging = practice::dragRegion (event.getMouseDownX(), event.position.x, width, duration(), app.loop());
    repaint();
}

void WaveformView::mouseUp (const juce::MouseEvent& event)
{
    dragging.reset();
    const auto width = static_cast<double> (getWidth());
    const auto travel = static_cast<double> (event.position.x - event.mouseDownPosition.x);
    if (std::abs (travel) < practice::clickTolerance)
        app.seek (practice::fraction (event.position.x, width) * duration());
    else if (const auto region =
                 practice::dragRegion (event.mouseDownPosition.x, event.position.x, width, duration(), app.loop()))
    {
        app.setLoop (region);
        app.seek (region->start());
    }
    repaint();
}

void WaveformView::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto width = bounds.getWidth();
    const auto height = bounds.getHeight();
    const auto mid = height / 2.0f;
    const auto songDuration = juce::jmax (duration(), 0.001);
    const auto progress = app.currentTime() / songDuration;
    const auto secondary = Theme::colour (*this, secondaryTextColourId);
    const auto accent = Theme::colour (*this, accentColourId);
    const auto ink = Theme::colour (*this, inkColourId);

    juce::Path clip;
    clip.addRoundedRectangle (bounds, 8.0f);
    g.reduceClipRegion (clip);
    g.setColour (secondary.withMultipliedAlpha (0.10f));
    g.fillRect (bounds);

    const auto x = [&] (double time) { return static_cast<float> (width * time / songDuration); };
    const auto region = displayedRegion();
    if (region)
    {
        g.setColour (accent.withAlpha (0.22f));
        g.fillRect (juce::Rectangle<float> (x (region->start()), 0.0f, x (region->duration()), height));
    }

    const auto& peaks = app.waveform();
    if (! peaks.empty())
    {
        const auto step = width / static_cast<float> (peaks.size());
        juce::RectangleList<float> played, unplayed;
        for (std::size_t i = 0; i < peaks.size(); ++i)
        {
            const auto h = juce::jmax (1.0f, peaks[i] * (height - 8.0f));
            const juce::Rectangle<float> bar (static_cast<float> (i) * step, mid - h / 2.0f, juce::jmax (step - 0.5f, 0.5f), h);
            if (static_cast<double> (i) / static_cast<double> (peaks.size()) < progress)
                played.add (bar);
            else
                unplayed.add (bar);
        }
        g.setColour (secondary.withMultipliedAlpha (0.55f));
        g.fillRectList (unplayed);
        g.setColour (accent);
        g.fillRectList (played);
    }
    else
    {
        g.setColour (secondary);
        g.fillRect (0.0f, mid - 0.5f, width, 1.0f);
    }

    if (const auto& analysis = app.analysis())
    {
        // Beat grid ticks along the top edge; bar starts are taller.
        const auto beats = analysis->beatTimes (songDuration);
        if (width / static_cast<float> (juce::jmax<std::size_t> (beats.size(), 1)) >= 3.0f)
        {
            juce::RectangleList<float> ticks, bars;
            for (std::size_t index = 0; index < beats.size(); ++index)
            {
                const auto bx = x (beats[index]);
                if (analysis->isDownbeat (static_cast<int> (index)))
                    bars.add ({ bx, 0.0f, 1.0f, 9.0f });
                else
                    ticks.add ({ bx, 0.0f, 1.0f, 4.0f });
            }
            g.setColour (secondary.withMultipliedAlpha (0.5f));
            g.fillRectList (ticks);
            g.setColour (secondary.withMultipliedAlpha (0.9f));
            g.fillRectList (bars);
        }
    }

    if (region)
    {
        for (const auto time : { region->start(), region->end() })
        {
            const auto edge = x (time);
            g.setColour (ink);
            g.fillRect (edge - 1.5f, 0.0f, 3.0f, height);
            const juce::Rectangle<float> handle (juce::jmin (width - 12.0f, juce::jmax (0.0f, edge - 6.0f)), mid - 15.0f, 12.0f, 30.0f);
            g.fillRoundedRectangle (handle, 5.0f);
            g.setColour (Theme::colour (*this, panelBackgroundColourId));
            g.fillRect (handle.getCentreX() - 1.0f, mid - 7.0f, 2.0f, 14.0f);
        }
    }

    g.setColour (Theme::colour (*this, primaryTextColourId));
    g.fillRect (static_cast<float> (width * progress) - 1.0f, 0.0f, 2.0f, height);
}
} // namespace gc::gui
