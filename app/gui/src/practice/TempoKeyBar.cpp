#include "gc/gui/practice/TempoKeyBar.h"

#include "gc/gui/Theme.h"
#include "gc/gui/Typography.h"
#include "gc/gui/practice/PracticeFormat.h"
#include "gc/support/Localization.h"

#include <cmath>

namespace gc::gui
{
namespace
{
constexpr int rowHeight = 34;
constexpr int rowGap = 8;
constexpr int groupGap = 12;
constexpr int volumeWidth = 70;

constexpr int keyGlyphWidth = 16;
constexpr int controlHeight = 22; // regular SwiftUI controls on macOS

// Swift: the bar is .font(.callout); the tempo .headline, "Original" .caption.
juce::Font tempoFont() { return Typography::font (TextStyle::headline); }
juce::Font captionFont() { return Typography::font (TextStyle::caption); }
juce::Font controlFont() { return Typography::font (TextStyle::callout); }

juce::String utf8 (const std::string& text) { return juce::String::fromUTF8 (text.c_str()); }

juce::String confidenceText (const char* key, double confidence)
{
    return gc::tr (key, static_cast<int> (confidence * 100.0));
}

void showMenu (juce::PopupMenu menu, juce::Component& target)
{
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target));
}
} // namespace

TempoKeyBar::TempoKeyBar (app::AppController& controller)
    : app (controller),
      tempoMenuButton ("tempoMenu", practice::glyphs::sliders),
      metronomeToggle ("metronome", practice::glyphs::metronome),
      meterButton ("meter", {}),
      keyButton ("key", {}),
      lights (controller)
{
    setComponentID ("tempoKeyBar");

    // Borderless menus (.menuStyle(.borderlessButton)) take the tint and a chevron.
    tempoMenuButton.setTint (accentColourId);
    tempoMenuButton.setMenuIndicator (practice::IconButton::MenuIndicator::chevron);
    meterButton.setTint (accentColourId);
    meterButton.setMenuIndicator (practice::IconButton::MenuIndicator::chevron);
    // The key is a bordered pull-down with the tinted badge.
    keyButton.setBordered (true);
    keyButton.setMenuIndicator (practice::IconButton::MenuIndicator::badge);
    tempoMenuButton.onClick = [this] { showMenu (tempoMenu(), tempoMenuButton); };
    tapButton.setComponentID ("tap");
    tapButton.onClick = [this] { app.tap(); };

    for (auto* button : { &meterButton, &keyButton })
        button->setFont (controlFont());
    meterButton.onClick = [this] { showMenu (meterMenu(), meterButton); };
    keyButton.onClick = [this] { showMenu (keyMenu(), keyButton); };

    metronomeToggle.setBordered (true);
    metronomeToggle.setFont (controlFont());
    metronomeToggle.onClick = [this] { app.setMetronome (! app.practice().metronome); };

    clickVolume.setComponentID ("clickVolume");
    clickVolume.setSliderStyle (juce::Slider::LinearHorizontal);
    clickVolume.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    clickVolume.setRange (0.0, 1.0);
    clickVolume.onValueChange = [this] { app.setClickVolume (static_cast<float> (clickVolume.getValue())); };

    countIn.setComponentID ("countIn");
    countIn.onChange = [this] {
        if (countIn.getSelectedItemIndex() >= 0)
            app.setCountIn (countIn.getSelectedItemIndex());
    };

    for (juce::Component* child : std::initializer_list<juce::Component*> {
             &tempoMenuButton, &tapButton, &meterButton, &keyButton, &metronomeToggle, &lights, &clickVolume, &countIn })
        addChildComponent (child);
    refresh();
}

int TempoKeyBar::tempoWidth() const
{
    return juce::jmax (practice::textWidth (tempoFont(), tempo), practice::textWidth (captionFont(), original), 64);
}

int TempoKeyBar::preferredHeight (int width) const
{
    if (! app.analysis())
        return 0;
    return fitsOneRow (width) ? rowHeight : 2 * rowHeight + rowGap;
}

bool TempoKeyBar::fitsOneRow (int width) const
{
    const auto tempoGroup = 16 + 6 + tempoWidth() + 6 + tempoMenuButton.idealWidth() + 6
                            + practice::textWidth (controlFont(), tapButton.getButtonText()) + 20;
    const auto metronomeGroup = metronomeToggle.idealWidth() + 8 + lights.idealWidth() + 8 + volumeWidth + 8
                                + countIn.getWidth();
    const auto total = tempoGroup + groupGap + meterButton.idealWidth() + groupGap + keyGlyphWidth + 6 + keyButton.idealWidth()
                       + groupGap + metronomeGroup;
    return total <= width;
}

void TempoKeyBar::refresh()
{
    const auto& analysis = app.analysis();
    for (auto* child : getChildren())
        child->setVisible (analysis.has_value());

    tapButton.setButtonText (gc::tr ("Tap"));
    tapButton.setTooltip (gc::tr ("Tap along to set the tempo (T)"));
    tempoMenuButton.setTooltip (gc::tr ("Correct tempo and beat grid"));
    metronomeToggle.setText (gc::tr ("Click"));
    metronomeToggle.setTooltip (gc::tr ("Metronome on the beat grid (K)"));
    clickVolume.setTitle (gc::tr ("Metronome volume"));
    meterButton.setTitle (gc::tr ("Time signature"));
    countIn.setTitle (gc::tr ("Count-in"));

    const auto& practice = app.practice();
    metronomeToggle.setToggleState (practice.metronome, juce::dontSendNotification);
    metronomeToggle.setTint (primaryTextColourId); // white on the tint while on
    clickVolume.setValue (practice.clickVolume, juce::dontSendNotification);

    const juce::String countInChoices[] = { gc::tr ("No count-in"), gc::tr ("Count-in 1 bar"), gc::tr ("Count-in 2 bars") };
    if (countIn.getNumItems() != 3 || countIn.getItemText (0) != countInChoices[0])
    {
        countIn.clear (juce::dontSendNotification);
        for (int i = 0; i < 3; ++i)
            countIn.addItem (countInChoices[i], i + 1);
    }
    countIn.setSelectedItemIndex (juce::jlimit (0, 2, practice.countInBars), juce::dontSendNotification);
    auto countInWidth = 0;
    for (const auto& choice : countInChoices)
        countInWidth = juce::jmax (countInWidth, practice::textWidth (controlFont(), choice));
    countIn.setSize (countInWidth + 36, controlHeight);

    if (! analysis)
    {
        tempo = original = {};
        repaint();
        return;
    }

    const auto automaticMeter = ! analysis->meterOverride.has_value();
    meterButton.setText (practice::meterText (*analysis));
    meterButton.setTooltip (automaticMeter ? confidenceText ("Detected, confidence {1}%. Check by ear and correct if needed.",
                                                             analysis->meterConfidence())
                                           : gc::tr ("Set by you"));
    keyButton.setText (practice::keyText (*analysis, app.transposition()));
    keyButton.setTooltip (analysis->keyOverride
                              ? gc::tr ("Set by you")
                              : confidenceText ("Detected, confidence {1}%. Relative major/minor keys are easily confused.",
                                                analysis->keyConfidence));
    tick();
    resized();
    repaint();
}

void TempoKeyBar::tick()
{
    const auto& analysis = app.analysis();
    if (! analysis)
        return;
    const auto time = app.currentTime();
    const auto rate = app.practice().rate;
    auto newTempo = practice::bpmText (*analysis, rate, time);
    auto newOriginal = rate != 1.0f ? practice::originalBpmText (*analysis, time) : juce::String();
    if (newTempo != tempo || newOriginal != original)
    {
        const auto widthChanged = tempoWidth() != juce::jmax (practice::textWidth (tempoFont(), newTempo),
                                                              practice::textWidth (captionFont(), newOriginal), 64);
        tempo = std::move (newTempo);
        original = std::move (newOriginal);
        if (widthChanged)
            resized();
        repaint (tempoArea);
    }
    if (app.isPlaying())
        lights.repaint();
}

juce::String TempoKeyBar::getTooltip()
{
    const auto& analysis = app.analysis();
    if (! analysis || ! tempoArea.contains (getMouseXYRelative()))
        return {};
    return analysis->bpmOverride ? gc::tr ("Set by you")
                                 : confidenceText ("Detected, confidence {1}%. Check by ear and correct if needed.",
                                                   analysis->bpmConfidence);
}

juce::PopupMenu TempoKeyBar::tempoMenu()
{
    juce::PopupMenu menu;
    const auto& analysis = app.analysis();
    if (! analysis)
        return menu;
    if (analysis->detectedBeats)
    {
        const auto following = analysis->followsTempoChanges();
        menu.addItem (gc::tr ("Follow tempo changes"), true, following, [this, following] { app.followTempoChanges (! following); });
        menu.addSeparator();
    }
    menu.addItem (gc::tr ("Half Tempo"), [this] { app.adjustTempo ([] (double bpm) { return bpm / 2; }); });
    menu.addItem (gc::tr ("Double Tempo"), [this] { app.adjustTempo ([] (double bpm) { return bpm * 2; }); });
    menu.addItem (gc::tr ("+1 BPM"), [this] { app.adjustTempo ([] (double bpm) { return std::round (bpm) + 1; }); });
    menu.addItem (gc::tr ("−1 BPM"), [this] { app.adjustTempo ([] (double bpm) { return std::round (bpm) - 1; }); });
    menu.addSeparator();
    menu.addItem (gc::tr ("Set Beat 1 at Playhead"), [this] { app.setBeatOneAtPlayhead(); });
    menu.addSeparator();
    menu.addItem (gc::tr ("Reset to Detected"), analysis->hasCorrections(), false, [this] { app.resetAnalysisCorrections(); });
    menu.addItem (gc::tr ("Analyse Again"), [this] { app.reanalyze(); });
    return menu;
}

juce::PopupMenu TempoKeyBar::meterMenu()
{
    juce::PopupMenu menu;
    const auto& analysis = app.analysis();
    if (! analysis)
        return menu;
    if (analysis->clickDivision() > 1)
        menu.addItem (gc::tr ("{1} clicks per pulse", analysis->clickDivision()), false, false, std::function<void()> {});
    menu.addSectionHeader (gc::tr ("Time signature"));
    const auto detected = analysis->detectedMeter ? utf8 (meterLabel (analysis->detectedMeter->meter))
                                                  : juce::String::fromUTF8 ("≈4/4");
    const auto current = analysis->meterOverride;
    menu.addItem (gc::tr ("Automatic ({1})", detected), true, ! current.has_value(),
                  [this] { app.updateAnalysis ([] (SongAnalysis& a) { a.meterOverride.reset(); }); });
    menu.addSeparator();
    for (const auto meter : allMeters)
        menu.addItem (utf8 (meterLabel (meter)), true, current == meter,
                      [this, meter] { app.updateAnalysis ([meter] (SongAnalysis& a) { a.meterOverride = meter; }); });
    menu.addSeparator();
    menu.addItem (gc::tr ("Set Beat 1 at Playhead"), [this] { app.setBeatOneAtPlayhead(); });
    return menu;
}

juce::PopupMenu TempoKeyBar::keyMenu()
{
    juce::PopupMenu menu;
    const auto& analysis = app.analysis();
    if (! analysis)
        return menu;
    const auto current = analysis->key();
    for (const auto& key : MusicalKey::all())
        menu.addItem (utf8 (key.name()), true, current == key, [this, key] { app.setKey (key); });
    return menu;
}

void TempoKeyBar::resized()
{
    tempoArea = tempoGlyphArea = keyGlyphArea = {};
    if (! app.analysis())
        return;
    const auto oneRow = fitsOneRow (getWidth());
    auto bounds = getLocalBounds();
    auto first = bounds.removeFromTop (rowHeight);
    auto second = oneRow ? first : bounds.withTrimmedTop (rowGap).removeFromTop (rowHeight);

    const auto centred = [] (juce::Rectangle<int> row, int width, int height) {
        return row.removeFromLeft (width).withSizeKeepingCentre (width, height);
    };

    // Tempo: glyph, readout, corrections menu, Tap.
    tempoGlyphArea = first.removeFromLeft (16).withSizeKeepingCentre (16, 16);
    first.removeFromLeft (6);
    tempoArea = first.removeFromLeft (tempoWidth());
    first.removeFromLeft (6);
    const auto tempoMenuWidth = tempoMenuButton.idealWidth();
    tempoMenuButton.setBounds (centred (first, tempoMenuWidth, controlHeight));
    first.removeFromLeft (tempoMenuWidth + 6);
    const auto tapWidth = practice::textWidth (controlFont(), tapButton.getButtonText()) + 20;
    tapButton.setBounds (centred (first, tapWidth, controlHeight));
    first.removeFromLeft (tapWidth + groupGap);

    meterButton.setBounds (centred (first, meterButton.idealWidth(), controlHeight));
    first.removeFromLeft (meterButton.idealWidth() + groupGap);

    if (oneRow)
    {
        keyGlyphArea = first.removeFromLeft (keyGlyphWidth).withSizeKeepingCentre (keyGlyphWidth, keyGlyphWidth);
        first.removeFromLeft (6);
        keyButton.setBounds (centred (first, keyButton.idealWidth(), controlHeight));
        first.removeFromLeft (keyButton.idealWidth());
        // Spacer: the metronome group sits at the right edge.
        second = first;
        const auto metronomeGroup = metronomeToggle.idealWidth() + 8 + lights.idealWidth() + 8 + volumeWidth + 8
                                    + countIn.getWidth();
        second.removeFromLeft (juce::jmax (0, second.getWidth() - metronomeGroup));
    }
    else
    {
        // Swift's wrapped layout: the key's pop-up is not fixed-size, so it
        // fills the rest of the first row after its glyph.
        keyGlyphArea = first.removeFromLeft (keyGlyphWidth).withSizeKeepingCentre (keyGlyphWidth, keyGlyphWidth);
        first.removeFromLeft (6);
        const auto keyWidth = juce::jmax (0, first.getWidth());
        keyButton.setBounds (first.withSizeKeepingCentre (keyWidth, controlHeight));
    }

    metronomeToggle.setBounds (centred (second, metronomeToggle.idealWidth(), controlHeight));
    second.removeFromLeft (metronomeToggle.idealWidth() + 8);
    lights.setBounds (centred (second, lights.idealWidth(), rowHeight));
    second.removeFromLeft (lights.idealWidth() + 8);
    clickVolume.setBounds (centred (second, volumeWidth, 20));
    second.removeFromLeft (volumeWidth + 8);
    countIn.setBounds (centred (second, countIn.getWidth(), controlHeight));
}

void TempoKeyBar::paint (juce::Graphics& g)
{
    if (! app.analysis())
        return;
    const auto secondary = Theme::colour (*this, secondaryTextColourId);
    g.setColour (secondary);
    g.fillPath (practice::glyphs::metronome (tempoGlyphArea.toFloat()));
    if (! keyGlyphArea.isEmpty())
        g.fillPath (practice::glyphs::notes (keyGlyphArea.toFloat()));

    auto area = tempoArea;
    if (original.isNotEmpty())
    {
        auto top = area.removeFromTop (area.getHeight() / 2 + 3);
        g.setColour (Theme::colour (*this, primaryTextColourId));
        g.setFont (tempoFont());
        g.drawText (tempo, top.withTrimmedBottom (1), juce::Justification::bottomLeft, false);
        g.setColour (secondary);
        g.setFont (captionFont());
        g.drawText (original, area, juce::Justification::topLeft, false);
    }
    else
    {
        g.setColour (Theme::colour (*this, primaryTextColourId));
        g.setFont (tempoFont());
        g.drawText (tempo, area, juce::Justification::centredLeft, false);
    }
}
} // namespace gc::gui
