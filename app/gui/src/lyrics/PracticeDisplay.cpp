#include "gc/gui/lyrics/PracticeDisplay.h"
#include "gc/gui/Typography.h"

#include "gc/gui/Theme.h"
#include "gc/gui/lyrics/LyricsEditor.h"

#include <cmath>

namespace gc::gui
{
namespace
{
using Display = app::PracticeDisplay;
constexpr Display displays[] = { Display::diagrams, Display::lyrics, Display::songbook };
constexpr int controlHeight = 20, spacing = 12, emptyHeight = 150;

/** SF Symbol "square.and.pencil" stand-in. */
std::unique_ptr<juce::Drawable> pencilGlyph (juce::Colour colour)
{
    juce::Path square;
    square.startNewSubPath (9, 3);
    square.lineTo (3, 3);
    square.lineTo (3, 17);
    square.lineTo (17, 17);
    square.lineTo (17, 11);
    juce::Path pencil;
    pencil.startNewSubPath (8, 12);
    pencil.lineTo (8.6f, 9.4f);
    pencil.lineTo (16, 2);
    pencil.lineTo (18, 4);
    pencil.lineTo (10.6f, 11.4f);
    pencil.closeSubPath();
    juce::Path both;
    juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (both, square);
    juce::Path pencilOutline;
    juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)
        .createStrokedPath (pencilOutline, pencil);
    both.addPath (pencilOutline);
    auto drawable = std::make_unique<juce::DrawablePath>();
    drawable->setPath (both);
    drawable->setFill (colour);
    return drawable;
}

/** SF Symbol "text.quote" stand-in: a quote mark and three lines. */
void paintQuoteGlyph (juce::Graphics& g, juce::Rectangle<float> area)
{
    const auto w = area.getWidth(), h = area.getHeight();
    for (int i = 0; i < 2; ++i)
    {
        const auto x = area.getX() + (float) i * w * 0.2f;
        g.fillEllipse (x, area.getY() + h * 0.05f, w * 0.16f, w * 0.16f);
    }
    g.fillRoundedRectangle (area.getX() + w * 0.48f, area.getY() + h * 0.08f, w * 0.52f, h * 0.1f, h * 0.05f);
    g.fillRoundedRectangle (area.getX() + w * 0.48f, area.getY() + h * 0.32f, w * 0.52f, h * 0.1f, h * 0.05f);
    g.fillRoundedRectangle (area.getX(), area.getY() + h * 0.58f, w, h * 0.1f, h * 0.05f);
    g.fillRoundedRectangle (area.getX(), area.getY() + h * 0.84f, w, h * 0.1f, h * 0.05f);
}
} // namespace

PracticeDisplay::PracticeDisplay (app::AppController& c) : controller (c)
{
    setComponentID ("practiceDisplay");
    for (std::size_t i = 0; i < segments.size(); ++i)
    {
        auto& button = segments[i];
        button.setRadioGroupId (0x16);
        button.setClickingTogglesState (false);
        button.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0)
                                  | (i + 1 < segments.size() ? juce::Button::ConnectedOnRight : 0));
        button.onClick = [this, i] { controller.setPracticeDisplay (displays[i]); };
        addAndMakeVisible (button);
    }
    segments[0].setComponentID ("display.diagrams");
    segments[1].setComponentID ("display.lyrics");
    segments[2].setComponentID ("display.songbook");

    edit.onClick = [this] { controller.setEditingLyrics (true); };
    addChildComponent (edit);

    emptyText.setJustificationType (juce::Justification::centred);
    emptyText.setFont (Typography::font (TextStyle::body));
    addChildComponent (emptyText);
    addLyrics.setComponentID ("addLyrics");
    Theme::setStyle (addLyrics, Theme::prominentStyle);
    addLyrics.onClick = [this] { controller.setEditingLyrics (true); };
    addChildComponent (addLyrics);

    relabel();
    lookAndFeelChanged();
    controller.addListener (this);
    gc::Localization::shared().addListener (this);
    update();
}

PracticeDisplay::~PracticeDisplay()
{
    gc::Localization::shared().removeListener (this);
    controller.removeListener (this);
    window.reset();
}

juce::TextButton& PracticeDisplay::segment (app::PracticeDisplay display) { return segments[(std::size_t) display]; }

std::optional<Song> PracticeDisplay::song() const
{
    const auto& id = controller.loadedSongID();
    return id ? controller.song (*id) : std::nullopt;
}

int PracticeDisplay::preferredHeight (int width) const
{
    int content = emptyHeight;
    if (guide)
        content = guide->preferredHeight (width);
    else if (reader)
        content = reader->preferredHeight();
    return controlHeight + spacing + content;
}

void PracticeDisplay::appControllerChanged() { update(); }

void PracticeDisplay::languageChanged()
{
    relabel();
    readerKey.reset(); // songbook rows do not depend on the language, but the reader's labels do
    update();
}

void PracticeDisplay::relabel()
{
    segments[0].setButtonText (gc::tr ("Chord diagrams"));
    segments[1].setButtonText (gc::tr ("Lyrics"));
    segments[2].setButtonText (gc::tr ("Lyrics + Chords"));
    edit.setTooltip (gc::tr ("Edit Lyrics…"));
    edit.setTitle (gc::tr ("Edit Lyrics…"));
    emptyText.setText (gc::tr ("Search LRCLIB, transcribe vocals, import a file or paste lyrics."), juce::dontSendNotification);
    addLyrics.setButtonText (gc::tr ("Add Lyrics…"));
}

void PracticeDisplay::lookAndFeelChanged()
{
    emptyText.setColour (juce::Label::textColourId, Theme::colour (*this, secondaryTextColourId));
    const auto glyph = pencilGlyph (Theme::colour (*this, primaryTextColourId));
    edit.setImages (glyph.get());
}

void PracticeDisplay::update()
{
    const auto current = song();
    const auto display = controller.practiceDisplay();
    for (std::size_t i = 0; i < segments.size(); ++i)
        segments[i].setToggleState (displays[i] == display, juce::dontSendNotification);

    hasLyrics = current && current->lyrics.has_value();
    edit.setVisible (hasLyrics && display != Display::diagrams);

    if (display == Display::diagrams)
    {
        reader.reset();
        readerKey.reset();
        if (! guide)
        {
            guide = std::make_unique<ChordGuideView> (controller);
            addAndMakeVisible (*guide);
        }
    }
    else if (hasLyrics)
    {
        guide.reset();
        ReaderKey key;
        key.lyrics = *current->lyrics;
        key.display = display;
        if (display == Display::songbook)
        {
            key.transpose = controller.transposition();
            if (const auto& analysis = controller.analysis())
                key.chords = analysis->chords;
            key.durationMs = std::llround (controller.engine().duration() * 1000);
        }
        if (! reader || readerKey != key)
        {
            const Lyrics lyrics (key.lyrics);
            const auto combined = display == Display::songbook;
            auto rows = combined ? lyrics.songbook (key.chords, controller.engine().duration(), key.transpose) : lyrics.lines();
            reader = std::make_unique<LyricsReader> (controller, std::move (rows), lyrics.isSynced(), combined);
            addAndMakeVisible (*reader);
            readerKey = key;
        }
    }
    else
    {
        guide.reset();
        reader.reset();
        readerKey.reset();
    }
    const auto empty = ! guide && ! reader;
    emptyText.setVisible (empty);
    addLyrics.setVisible (empty);

    const auto editing = controller.editingLyrics();
    if (editing != editorPresented)
        showEditor (editing);

    resized();
    const auto height = preferredHeight (getWidth());
    if (height != lastPreferredHeight)
    {
        lastPreferredHeight = height;
        if (onPreferredHeightChanged)
            onPreferredHeightChanged();
    }
}

void PracticeDisplay::showEditor (bool show)
{
    editorPresented = show;
    if (presentEditor)
    {
        presentEditor (show);
        return;
    }
    if (! show)
    {
        window.reset();
        return;
    }
    const auto current = song();
    if (! current)
        return;
    window = std::make_unique<LyricsEditorWindow> (controller, *current);
    if (isShowing())
        window->centreAroundComponent (this, window->getWidth(), window->getHeight());
    else
        window->centreWithSize (window->getWidth(), window->getHeight());
    window->setVisible (true);
    window->enterModalState (true, nullptr, false);
}

void PracticeDisplay::resized()
{
    auto area = getLocalBounds();
    auto row = area.removeFromTop (controlHeight);
    if (edit.isVisible())
    {
        edit.setBounds (row.removeFromRight (controlHeight)); // a borderless 20 pt icon button
        row.removeFromRight (8);
    }
    const auto segmentWidth = row.getWidth() / (int) segments.size();
    for (std::size_t i = 0; i < segments.size(); ++i)
        segments[i].setBounds (i + 1 == segments.size() ? row : row.removeFromLeft (segmentWidth));
    area.removeFromTop (spacing);

    if (guide)
        guide->setBounds (area.removeFromTop (guide->preferredHeight (getWidth())));
    if (reader)
        reader->setBounds (area.removeFromTop (reader->preferredHeight()));
    if (emptyText.isVisible())
    {
        auto box = area.removeFromTop (emptyHeight);
        box.removeFromTop (34); // the glyph
        emptyText.setBounds (box.removeFromTop (34).reduced (8, 0));
        box.removeFromTop (8);
        const auto width = juce::GlyphArrangement::getStringWidthInt (Typography::font (TextStyle::body),
                                                                     addLyrics.getButtonText())
                           + 36;
        addLyrics.setBounds (box.removeFromTop (28).withSizeKeepingCentre (width, 28));
    }
}

void PracticeDisplay::paint (juce::Graphics& g)
{
    if (emptyText.isVisible())
    {
        g.setColour (Theme::colour (*this, inkColourId));
        const auto top = (float) (controlHeight + spacing);
        paintQuoteGlyph (g, juce::Rectangle<float> ((float) getWidth() / 2 - 13, top + 4, 26, 24));
    }
}
} // namespace gc::gui
