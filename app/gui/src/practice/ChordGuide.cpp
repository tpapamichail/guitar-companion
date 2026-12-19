#include "gc/gui/practice/ChordGuide.h"

#include "gc/gui/Theme.h"
#include "gc/gui/lyrics/LocalizedNumber.h"

#include <cmath>

namespace gc::gui
{
namespace
{
/** Sizes of one layout (Swift `guide(_:large:stacked:)` frames and paddings). */
struct Metrics
{
    float padding;     ///< horizontal padding inside a panel
    float labelWidth;
    float diagramWidth, diagramHeight;
    float innerSpacing; ///< label ↔ diagram
    float spacing;      ///< panel ↔ change target
    float targetWidth;  ///< change target minimum width
    float titleSize, nameSize, nameHeight, readingSize;
    float countdownSize, trackHeight, dotRadius;
    bool stacked;
};

Metrics metrics (ChordGuideView::Layout layout)
{
    switch (layout)
    {
        case ChordGuideView::Layout::large: return { 16, 158, 152, 142, 16, 24, 140, 17, 56, 68, 15, 22, 30, 12, false };
        case ChordGuideView::Layout::regular: return { 8, 102, 106, 98, 6, 12, 96, 13, 36, 46, 13, 15, 24, 9, false };
        case ChordGuideView::Layout::stacked: break;
    }
    return { 8, 102, 106, 98, 4, 12, 96, 13, 36, 46, 13, 15, 24, 9, true };
}

constexpr float verticalPadding = 8;

float titleHeight (const Metrics& m) { return m.titleSize + 5; }
float readingHeight (const Metrics& m) { return m.readingSize + 5; }

float labelHeight (const Metrics& m, bool withReading)
{
    return titleHeight (m) + m.nameHeight + (withReading ? readingHeight (m) : 0.0f);
}

float panelWidth (const Metrics& m)
{
    return m.stacked ? m.padding * 2 + std::max (m.labelWidth, m.diagramWidth)
                     : m.padding * 2 + m.labelWidth + m.innerSpacing + m.diagramWidth;
}

float panelHeight (const Metrics& m, bool withReading)
{
    const auto label = labelHeight (m, withReading);
    return verticalPadding * 2 + (m.stacked ? label + m.innerSpacing + m.diagramHeight : std::max (label, m.diagramHeight));
}

constexpr float practiceTitleHeight = 32;

juce::String chordName (const std::optional<ChordGuide::Entry>& entry)
{
    if (! entry)
        return juce::String::fromUTF8 ("–");
    return (entry->isUncertain ? juce::String::fromUTF8 ("≈") : juce::String()) + juce::String (entry->chord.name());
}

ChordGuideViewModel::Panel panel (const std::optional<ChordGuide::Entry>& entry, juce::String title,
                                  const juce::String& language)
{
    ChordGuideViewModel::Panel p;
    p.title = std::move (title);
    p.name = chordName (entry);
    p.present = entry.has_value();
    if (entry)
    {
        p.shape = guitarShape (entry->chord);
        if (const auto reading = entry->chord.secondaryName (language.toStdString()))
            p.reading = juce::String::fromUTF8 (reading->c_str());
    }
    return p;
}

/** A metronome outline (SF Symbol "metronome" stand-in). */
juce::Path metronomeGlyph (juce::Rectangle<float> area)
{
    juce::Path p;
    const auto w = area.getWidth(), h = area.getHeight();
    p.startNewSubPath (area.getX() + w * 0.32f, area.getY());
    p.lineTo (area.getX() + w * 0.68f, area.getY());
    p.lineTo (area.getRight(), area.getBottom());
    p.lineTo (area.getX(), area.getBottom());
    p.closeSubPath();
    p.startNewSubPath (area.getCentreX(), area.getY() + h * 0.82f);
    p.lineTo (area.getX() + w * 0.86f, area.getY() + h * 0.12f);
    return p;
}
} // namespace

ChordGuideViewModel ChordGuideViewModel::make (const ChordGuide& cue, bool playing, const juce::String& language)
{
    ChordGuideViewModel m;
    m.countIn = cue.isCountingIn;
    m.current = panel (cue.current, cue.isCountingIn ? gc::tr ("Count-in") : gc::tr ("Now"), language);
    m.next = panel (cue.next, gc::tr ("Next"), language);
    m.hit = cue.isOnset && playing;
    m.progress = cue.progress;
    if (cue.secondsRemaining)
        m.remaining = gc::tr ("In {1} s", localizedDecimal (std::ceil (*cue.secondsRemaining * 10) / 10, 1, language));
    return m;
}

//==============================================================================
ChordGuideView::ChordGuideView (app::AppController& c) : controller (c)
{
    setComponentID ("chordGuide");
    // Label before diagram in each panel (Swift combines each panel into one element).
    addChildComponent (nowElement);
    addChildComponent (currentFrets);
    addChildComponent (nextElement);
    addChildComponent (nextFrets);
    controller.addListener (this);
    gc::Localization::shared().addListener (this);
    refresh();
}

ChordGuideView::~ChordGuideView()
{
    gc::Localization::shared().removeListener (this);
    controller.removeListener (this);
}

ChordGuideView::Layout ChordGuideView::chooseLayout (int width, bool focusMode)
{
    // ViewThatFits: the large (focus) or regular row, else the stacked one.
    const auto row = focusMode ? Layout::large : Layout::regular;
    if (width >= requiredWidth (row))
        return row;
    if (focusMode && width >= requiredWidth (Layout::regular))
        return Layout::regular;
    return Layout::stacked;
}

int ChordGuideView::requiredWidth (Layout layout)
{
    const auto m = metrics (layout);
    return (int) std::ceil (panelWidth (m) * 2 + m.spacing * 2 + m.targetWidth);
}

int ChordGuideView::preferredHeight (int width) const
{
    if (! hasAnalysis)
        return (int) practiceTitleHeight;
    const auto m = metrics (chooseLayout (width, controller.focusMode()));
    const auto withReading = viewModel.current.reading.has_value() || viewModel.next.reading.has_value();
    return (int) std::ceil (panelHeight (m, withReading));
}

void ChordGuideView::refresh() { update (false); }

juce::String ChordGuideView::getTooltip()
{
    if (hasAnalysis && viewModel.remaining && target.contains (getMouseXYRelative().toFloat()))
        return gc::tr ("The dot travels over the last four beats. Play the next chord when it reaches the ring.");
    return {};
}

void ChordGuideView::update (bool force)
{
    const auto& analysis = controller.analysis();
    const auto had = hasAnalysis;
    hasAnalysis = analysis.has_value();
    if (hasAnalysis)
    {
        const auto cue = controller.engine().chordGuide (*analysis, controller.transposition());
        auto fresh = ChordGuideViewModel::make (cue, controller.isPlaying(), gc::Localization::shared().language());
        const auto same = fresh.current.name == viewModel.current.name && fresh.next.name == viewModel.next.name
                          && fresh.current.title == viewModel.current.title && fresh.hit == viewModel.hit
                          && fresh.remaining == viewModel.remaining
                          && std::abs (fresh.progress - viewModel.progress) < 1e-4
                          && fresh.current.reading == viewModel.current.reading && had && ! force;
        viewModel = std::move (fresh);
        if (viewModel.current.shape)
            currentFrets.setShape (*viewModel.current.shape);
        if (viewModel.next.shape)
            nextFrets.setShape (*viewModel.next.shape);
        if (same)
            return;
    }
    else
    {
        viewModel = {};
    }
    currentFrets.setVisible (hasAnalysis && viewModel.current.shape.has_value());
    nextFrets.setVisible (hasAnalysis && viewModel.next.shape.has_value());
    updateAccessibility();
    layoutPanels();
    updateTimer();
    repaint();
}

void ChordGuideView::updateAccessibility()
{
    const auto text = [] (const ChordGuideViewModel::Panel& p) {
        return p.reading ? p.name + ", " + *p.reading : p.name;
    };
    nowElement.setTitle (viewModel.current.title);
    nowElement.setValueText (text (viewModel.current));
    nextElement.setTitle (viewModel.next.title);
    nextElement.setValueText (text (viewModel.next));
    nowElement.setVisible (hasAnalysis);
    nextElement.setVisible (hasAnalysis && viewModel.next.present); // Swift hides an empty Next
}

void ChordGuideView::updateTimer()
{
    const auto rate = ! hasAnalysis ? 0 : controller.isPlaying() ? 60 : 10;
    if (rate == timerRate)
        return;
    timerRate = rate;
    if (rate == 0)
        stopTimer();
    else
        startTimerHz (rate);
}

void ChordGuideView::timerCallback() { refresh(); }

// Focus mode, transposition, analysis or language: lay out again.
void ChordGuideView::appControllerChanged() { update (true); }
void ChordGuideView::languageChanged() { update (true); }

void ChordGuideView::resized() { layoutPanels(); }

void ChordGuideView::layoutPanels()
{
    currentLayout = chooseLayout (getWidth(), controller.focusMode());
    const auto m = metrics (currentLayout);
    const auto bounds = getLocalBounds().toFloat();
    const auto withReading = viewModel.current.reading.has_value() || viewModel.next.reading.has_value();
    const auto height = std::min (bounds.getHeight(), panelHeight (m, withReading));
    const auto width = panelWidth (m);
    const auto label = labelHeight (m, withReading);

    currentBox = { bounds.getX(), bounds.getY(), width, height };
    nextBox = { bounds.getRight() - width, bounds.getY(), width, height };
    target = juce::Rectangle<float> (currentBox.getRight() + m.spacing, bounds.getY(),
                                     std::max (0.0f, nextBox.getX() - m.spacing - currentBox.getRight() - m.spacing), height);

    const auto inner = [&] (juce::Rectangle<float> box) { return box.reduced (m.padding, verticalPadding); };
    if (m.stacked)
    {
        for (auto [box, labelArea, diagramArea] : { std::tuple { currentBox, &currentLabel, &currentDiagramArea },
                                                    std::tuple { nextBox, &nextLabel, &nextDiagramArea } })
        {
            auto area = inner (box);
            *labelArea = area.removeFromTop (label).withSizeKeepingCentre (m.labelWidth, label);
            area.removeFromTop (m.innerSpacing);
            *diagramArea = area.removeFromTop (m.diagramHeight).withSizeKeepingCentre (m.diagramWidth, m.diagramHeight);
        }
    }
    else
    {
        auto area = inner (currentBox);
        currentLabel = area.removeFromLeft (m.labelWidth).withSizeKeepingCentre (m.labelWidth, label);
        area.removeFromLeft (m.innerSpacing);
        currentDiagramArea = area.removeFromLeft (m.diagramWidth).withSizeKeepingCentre (m.diagramWidth, m.diagramHeight);

        area = inner (nextBox);
        nextDiagramArea = area.removeFromLeft (m.diagramWidth).withSizeKeepingCentre (m.diagramWidth, m.diagramHeight);
        area.removeFromLeft (m.innerSpacing);
        nextLabel = area.removeFromLeft (m.labelWidth).withSizeKeepingCentre (m.labelWidth, label);
    }
    currentFrets.setBounds (currentDiagramArea.toNearestInt());
    nextFrets.setBounds (nextDiagramArea.toNearestInt());
    nowElement.setBounds (currentLabel.toNearestInt());
    nextElement.setBounds (nextLabel.toNearestInt());
}

void ChordGuideView::paint (juce::Graphics& g)
{
    if (! hasAnalysis)
    {
        // "Practice" title with the metronome glyph.
        const auto ink = Theme::colour (*this, primaryTextColourId);
        auto area = getLocalBounds().toFloat().removeFromTop (practiceTitleHeight);
        g.setColour (Theme::colour (*this, inkColourId));
        g.strokePath (metronomeGlyph (area.removeFromLeft (22).withSizeKeepingCentre (18, 20)),
                      juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        area.removeFromLeft (8);
        g.setColour (ink);
        g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        g.drawText (gc::tr ("Practice"), area, juce::Justification::centredLeft, true);
        return;
    }
    paintPanel (g, viewModel.current, currentBox, currentLabel, currentDiagramArea, true);
    if (viewModel.next.present)
        paintPanel (g, viewModel.next, nextBox, nextLabel, nextDiagramArea, false);
    if (viewModel.remaining)
        paintChangeTarget (g, target);
}

void ChordGuideView::paintPanel (juce::Graphics& g, const ChordGuideViewModel::Panel& p, juce::Rectangle<float> box,
                                 juce::Rectangle<float> label, juce::Rectangle<float> diagram, bool current)
{
    const auto m = metrics (currentLayout);
    const auto accent = Theme::colour (*this, accentColourId);
    const auto ink = Theme::colour (*this, inkColourId);
    const auto text = Theme::colour (*this, primaryTextColourId);
    const auto secondary = Theme::colour (*this, secondaryTextColourId);

    g.setColour (current ? accent.withAlpha (viewModel.hit ? 0.24f : 0.09f) : secondary.withMultipliedAlpha (0.06f));
    g.fillRoundedRectangle (box, Theme::corner);
    if (current && viewModel.hit)
    {
        g.setColour (ink);
        g.drawRoundedRectangle (box.reduced (1), Theme::corner, 2.0f);
    }

    auto area = label;
    g.setColour (current ? ink : secondary);
    g.setFont (juce::FontOptions (m.titleSize, juce::Font::bold));
    g.drawText (p.title, area.removeFromTop (titleHeight (m)), juce::Justification::centred, true);

    // Chord name: bold, shrinking down to 42 % to fit (minimumScaleFactor).
    auto nameFont = juce::Font (juce::FontOptions (m.nameSize, juce::Font::bold));
    const auto nameWidth = juce::GlyphArrangement::getStringWidth (nameFont, p.name);
    if (nameWidth > label.getWidth())
        nameFont = nameFont.withHeight (std::max (m.nameSize * 0.42f, m.nameSize * label.getWidth() / nameWidth));
    g.setColour (current ? ink : text);
    g.setFont (nameFont);
    g.drawText (p.name, area.removeFromTop (m.nameHeight), juce::Justification::centred, false);

    if (p.reading)
    {
        g.setColour (secondary);
        g.setFont (juce::FontOptions (m.readingSize));
        g.drawFittedText (*p.reading, area.removeFromTop (readingHeight (m)).toNearestInt(), juce::Justification::centred, 1,
                          0.75f);
    }

    if (! p.shape)
    {
        // No chord: the metronome during the count-in, otherwise notes.
        g.setColour (secondary);
        if (current && viewModel.countIn)
            g.strokePath (metronomeGlyph (diagram.withSizeKeepingCentre (24, 28)), juce::PathStrokeType (2.0f));
        else
        {
            g.setFont (juce::FontOptions (28.0f));
            g.drawText (juce::String::fromUTF8 ("♫"), diagram, juce::Justification::centred, false);
        }
    }
}

void ChordGuideView::paintChangeTarget (juce::Graphics& g, juce::Rectangle<float> area)
{
    const auto m = metrics (currentLayout);
    const auto ink = Theme::colour (*this, inkColourId);
    const auto accent = Theme::colour (*this, accentColourId);
    const auto secondary = Theme::colour (*this, secondaryTextColourId);
    const auto panel = Theme::colour (*this, panelBackgroundColourId);

    const auto textHeight = m.countdownSize + 6;
    const auto total = textHeight + 5 + m.trackHeight;
    auto column = area.withSizeKeepingCentre (area.getWidth(), total);
    g.setColour (ink);
    g.setFont (juce::FontOptions (m.countdownSize, juce::Font::bold));
    g.drawFittedText (*viewModel.remaining, column.removeFromTop (textHeight).toNearestInt(), juce::Justification::centred, 1,
                      0.7f);
    column.removeFromTop (5);
    const auto track = column.removeFromTop (m.trackHeight);

    const auto y = track.getCentreY();
    const auto radius = m.dotRadius;
    const auto left = track.getX() + radius + 1, right = track.getRight() - radius - 1;
    const auto width = std::max (0.0f, right - left);
    const auto fraction = (float) juce::jlimit (0.0, 1.0, viewModel.progress);
    const auto x = left + fraction * width;
    const auto disk = [y] (float centre, float r) { return juce::Rectangle<float> (centre - r, y - r, r * 2, r * 2); };

    g.setColour (secondary.withMultipliedAlpha (0.22f));
    g.fillRect (juce::Rectangle<float> (left, y - 2, width, 4));
    g.setColour (accent);
    g.fillRect (juce::Rectangle<float> (left, y - 2, x - left, 4));
    for (int i = 0; i < 4; ++i)
    {
        const auto tick = left + width * (float) i / 4;
        g.setColour (tick <= x ? ink : secondary.withMultipliedAlpha (0.55f));
        g.fillEllipse (disk (tick, 3.5f));
    }
    g.setColour (viewModel.hit ? accent : panel);
    g.fillEllipse (disk (right, radius));
    g.setColour (ink);
    g.drawEllipse (disk (right, radius), 2.0f);
    g.fillEllipse (disk (right, 3));
    if (viewModel.progress > 0)
    {
        g.setColour (ink);
        g.fillEllipse (disk (x, radius * 0.85f));
        g.setColour (panel);
        g.drawEllipse (disk (x, radius * 0.85f), 1.5f);
    }
}
} // namespace gc::gui
