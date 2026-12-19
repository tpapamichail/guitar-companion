#include "gc/gui/practice/PracticeView.h"

#include "gc/gui/Theme.h"

namespace gc::gui
{
namespace
{
constexpr int padding = 16;
constexpr int spacing = 12;
constexpr int controlsGap = 24;
constexpr int laneGap = 4;
constexpr int rowGap = 10;
} // namespace

PracticeView::PracticeView (app::AppController& controller)
    : app (controller), quickMix (controller), waveform (controller), chordLane (controller), tempoKeyBar (controller),
      speed (controller), pitch (controller), loops (controller)
{
    setComponentID ("practiceView");
    for (juce::Component* child : std::initializer_list<juce::Component*> {
             &quickMix, &waveform, &chordLane, &tempoKeyBar, &speed, &pitch, &loops })
        addChildComponent (child);
    app.addListener (this);
    gc::Localization::shared().addListener (this);
    refresh();
    startTimerHz (30);
}

PracticeView::~PracticeView()
{
    stopTimer();
    gc::Localization::shared().removeListener (this);
    app.removeListener (this);
    if (display != nullptr)
        removeChildComponent (display.getComponent());
}

void PracticeView::setDisplayComponent (juce::Component* newDisplay, std::function<int (int)> height)
{
    if (display != nullptr && display.getComponent() != newDisplay)
        removeChildComponent (display.getComponent());
    display = newDisplay;
    displayHeight = newDisplay != nullptr ? std::move (height) : std::function<int (int)> {};
    if (newDisplay != nullptr)
        addAndMakeVisible (newDisplay);
    refresh();
}

int PracticeView::Layout::total() const
{
    auto height = 2 * padding;
    auto sections = 0;
    const auto add = [&] (int h) {
        if (h > 0)
        {
            height += h;
            ++sections;
        }
    };
    add (quickMix);
    add (display);
    add (waveform + (chordLane > 0 ? laneGap + chordLane : 0));
    add (tempo);
    add (1); // divider
    add (controls);
    return height + spacing * juce::jmax (0, sections - 1);
}

bool PracticeView::controlsFitOneRow (int width) const
{
    const auto inner = width - 2 * padding;
    return speed.idealWidth() + controlsGap + pitch.idealWidth() + controlsGap + loops.idealWidth() <= inner;
}

PracticeView::Layout PracticeView::layout (int width) const
{
    const auto inner = juce::jmax (0, width - 2 * padding);
    const auto focus = app.focusMode();
    Layout l;
    l.quickMix = quickMix.preferredHeight();
    l.display = display != nullptr && displayHeight ? juce::jmax (0, displayHeight (inner)) : 0;
    l.waveform = focus ? 170 : 116;
    l.chordLane = app.analysis() || app.analysisInProgress() ? (focus ? 36 : 28) : 0;
    l.tempo = tempoKeyBar.preferredHeight (inner);
    l.oneRow = controlsFitOneRow (width);
    const auto knobs = juce::jmax (SpeedControl::preferredHeight, PitchControl::preferredHeight);
    l.controls = l.oneRow ? knobs : LoopControls::preferredHeight + rowGap + knobs;
    return l;
}

int PracticeView::preferredHeight (int width) const { return layout (width).total(); }

void PracticeView::refresh()
{
    quickMix.refresh();
    tempoKeyBar.refresh();
    speed.refresh();
    pitch.refresh();
    loops.refresh();

    quickMix.setVisible (app.mixer().has_value());
    waveform.setVisible (true);
    chordLane.setVisible (app.analysis() || app.analysisInProgress());
    tempoKeyBar.setVisible (app.analysis().has_value());
    for (auto* control : std::initializer_list<juce::Component*> { &speed, &pitch, &loops })
        control->setVisible (true);

    resized();
    repaint();
    const auto height = preferredHeight (getWidth() > 0 ? getWidth() : 930);
    if (height != lastPreferredHeight)
    {
        lastPreferredHeight = height;
        if (onPreferredHeightChanged)
            onPreferredHeightChanged();
    }
}

void PracticeView::tick()
{
    const auto time = app.currentTime();
    if (! juce::exactlyEqual (time, lastTime) || app.isPlaying())
    {
        lastTime = time;
        waveform.repaint();
    }
    tempoKeyBar.tick();
}

void PracticeView::resized()
{
    const auto l = layout (getWidth());
    auto bounds = getLocalBounds().reduced (padding);
    const auto take = [&] (int height) {
        auto area = bounds.removeFromTop (height);
        bounds.removeFromTop (spacing);
        return area;
    };

    if (l.quickMix > 0)
        quickMix.setBounds (take (l.quickMix));
    if (display != nullptr && l.display > 0)
        display->setBounds (take (l.display));
    else if (display != nullptr)
        display->setBounds ({});

    auto lanes = take (l.waveform + (l.chordLane > 0 ? laneGap + l.chordLane : 0));
    waveform.setBounds (lanes.removeFromTop (l.waveform));
    if (l.chordLane > 0)
        chordLane.setBounds (lanes.withTrimmedTop (laneGap));
    if (l.tempo > 0)
        tempoKeyBar.setBounds (take (l.tempo));
    dividerArea = take (1);

    auto controls = bounds.removeFromTop (l.controls);
    const auto knobs = juce::jmax (SpeedControl::preferredHeight, PitchControl::preferredHeight);
    if (l.oneRow)
    {
        speed.setBounds (controls.removeFromLeft (speed.idealWidth()).withHeight (SpeedControl::preferredHeight));
        controls.removeFromLeft (controlsGap);
        pitch.setBounds (controls.removeFromLeft (pitch.idealWidth()).withHeight (PitchControl::preferredHeight));
        const auto loopWidth = loops.idealWidth();
        loops.setBounds (controls.removeFromRight (loopWidth).withHeight (LoopControls::preferredHeight));
    }
    else
    {
        loops.setBounds (controls.removeFromTop (LoopControls::preferredHeight)
                             .withWidth (juce::jmin (loops.idealWidth(), controls.getWidth())));
        controls.removeFromTop (rowGap);
        auto row = controls.removeFromTop (knobs);
        speed.setBounds (row.removeFromLeft (juce::jmin (speed.idealWidth(), row.getWidth())));
        row.removeFromLeft (controlsGap);
        pitch.setBounds (row.removeFromLeft (juce::jmin (pitch.idealWidth(), juce::jmax (0, row.getWidth()))));
    }
}

void PracticeView::paint (juce::Graphics& g)
{
    g.setColour (Theme::colour (*this, panelBackgroundColourId));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), Theme::corner);
    g.setColour (Theme::colour (*this, separatorColourId));
    g.fillRect (dividerArea);
}

void PracticeView::appControllerChanged() { refresh(); }

void PracticeView::languageChanged()
{
    waveform.setTooltip (gc::tr ("Drag a range to loop. Drag either handle to adjust it."));
    chordLane.setTooltip (gc::tr ("≈ indicates an uncertain chord. Click to jump."));
    refresh();
}

void PracticeView::timerCallback() { tick(); }
} // namespace gc::gui
