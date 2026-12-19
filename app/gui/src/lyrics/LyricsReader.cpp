#include "gc/gui/lyrics/LyricsReader.h"
#include "gc/gui/Typography.h"

#include "gc/gui/Accessibility.h"
#include "gc/gui/Theme.h"
#include "gc/gui/focus/FocusMode.h"
#include "gc/gui/lyrics/WordFlowLayout.h"
#include "gc/library/TimeFormatting.h"

#include <algorithm>

namespace gc::gui
{
namespace
{
constexpr int headerHeight = 30;
constexpr float rowSpacing = 4, rowPaddingV = 7, rowPaddingH = 10, timeWidth = 38, timeGap = 12, sidePadding = 8;

juce::String utf8 (const std::string& text) { return juce::String::fromUTF8 (text.data(), (int) text.size()); }

juce::Font rowFont (float size, bool combined)
{
    // .font(.system(size:, weight: combined ? .medium : .bold)): sizes are points.
    return Typography::font (size, combined ? FontWeight::medium : FontWeight::bold);
}

juce::Font timeFont() { return Typography::font (TextStyle::caption); } // .caption.monospacedDigit()
} // namespace

/** The rows: laid out once per width, painted, clickable. */
class LyricsReader::Content final : public juce::Component
{
public:
    explicit Content (LyricsReader& o) : owner (o) {}

    struct Word
    {
        juce::Point<float> position;
        juce::String chords, text;
        float width = 0;
    };
    struct Row
    {
        juce::Rectangle<int> bounds;
        juce::String time;
        /** Plain line (no words): wrapped text. */
        juce::TextLayout text;
        std::vector<Word> words;
        juce::Point<float> textOrigin;
        float wrapWidth = 0;
    };

    float fontSize() const
    {
        const auto m = FocusMetrics::of (owner.controller);
        return owner.combined ? m.songbookFontSize : m.lyricsFontSize;
    }

    void layoutRows (int width)
    {
        const auto size = fontSize();
        const auto font = rowFont (size, owner.combined);
        const auto chordFont = Typography::font (size * 0.85f, FontWeight::bold);
        rows.clear();
        rows.resize (owner.lines.size());
        float y = 0;
        for (std::size_t i = 0; i < owner.lines.size(); ++i)
        {
            const auto& line = owner.lines[i];
            auto& row = rows[i];
            auto textX = sidePadding + rowPaddingH;
            if (line.start)
            {
                row.time = utf8 (TimeFormatting::clock (*line.start));
                textX += timeWidth + timeGap;
            }
            const auto textWidth = std::max (40.0f, (float) width - sidePadding - rowPaddingH - textX);
            float textHeight = 0;
            if (line.words.empty())
            {
                const auto text = line.text.empty() && owner.synced ? juce::String::fromUTF8 ("♪") : utf8 (line.text);
                juce::AttributedString attributed;
                attributed.append (text, font, juce::Colours::black);
                attributed.setWordWrap (juce::AttributedString::byWord);
                row.text.createLayout (attributed, textWidth);
                row.wrapWidth = textWidth;
                textHeight = std::max (row.text.getHeight(), font.getHeight());
            }
            else
            {
                std::vector<juce::Point<float>> sizes;
                for (const auto& word : line.words)
                {
                    Word w;
                    juce::StringArray chords;
                    for (const auto& chord : word.chords)
                        chords.add (utf8 (chord));
                    w.chords = chords.isEmpty() ? juce::String (" ") : chords.joinIntoString ("  ");
                    w.text = utf8 (word.text);
                    w.width = std::max (juce::GlyphArrangement::getStringWidth (chordFont, w.chords),
                                        juce::GlyphArrangement::getStringWidth (font, w.text));
                    sizes.emplace_back (w.width, chordFont.getHeight() + 1 + font.getHeight());
                    row.words.push_back (std::move (w));
                }
                const auto flow = WordFlowLayout::arrange (sizes, textWidth, size * 0.30f);
                for (std::size_t k = 0; k < row.words.size(); ++k)
                    row.words[k].position = flow.positions[k];
                textHeight = flow.height;
            }
            const auto height = std::ceil (std::max (textHeight, 14.0f) + rowPaddingV * 2);
            row.bounds = juce::Rectangle<float> (sidePadding, y, (float) width - sidePadding * 2, height).toNearestInt();
            row.textOrigin = { textX, y + rowPaddingV };
            y += height + rowSpacing;
        }
        setSize (width, std::max (1, (int) std::ceil (y)));
        updateElements();
    }

    /** One screen-reader button per line (Swift: the rows are buttons, the
        sounding one `.isSelected`): the text, the time as its value, the
        chords as its description; pressing seeks like a click. */
    void updateElements()
    {
        while (elements.size() > rows.size())
            elements.pop_back();
        for (std::size_t i = 0; i < rows.size(); ++i)
        {
            if (i == elements.size())
            {
                elements.push_back (std::make_unique<accessibility::Element> ("lyrics.row." + juce::String ((int) i),
                                                                              juce::AccessibilityRole::button));
                addAndMakeVisible (*elements.back());
            }
            const auto& line = owner.lines[i];
            auto& element = *elements[i];
            juce::StringArray words, chords;
            for (const auto& word : line.words)
            {
                words.add (utf8 (word.text));
                for (const auto& chord : word.chords)
                    chords.add (utf8 (chord));
            }
            const auto text = (line.text.empty() ? words.joinIntoString (" ") : utf8 (line.text)).trim();
            const bool gap = text.isEmpty() || text == juce::String::fromUTF8 ("♪"); // an instrumental passage
            element.setTitle (gap ? gc::tr ("Instrumental") : text);
            element.setDescription (chords.joinIntoString (", "));
            element.setValueText (rows[i].time);
            element.setBounds (rows[i].bounds);
            if (owner.canActivate (i))
                element.setPressAction ([this, i] { owner.activate (i); });
            else
                element.setPressAction ({});
            element.setSelected (owner.synced ? std::optional<bool> (owner.active == i) : std::nullopt);
        }
    }

    void updateSelection()
    {
        for (std::size_t i = 0; i < elements.size(); ++i)
            elements[i]->setSelected (owner.synced ? std::optional<bool> (owner.active == i) : std::nullopt);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& o = owner;
        const auto text = Theme::colour (o, primaryTextColourId);
        const auto secondary = Theme::colour (o, secondaryTextColourId);
        const auto ink = Theme::colour (o, inkColourId);
        const auto accent = Theme::colour (o, accentColourId);
        const auto size = fontSize();
        const auto font = rowFont (size, o.combined);
        const auto chordFont = Typography::font (size * 0.85f, FontWeight::bold);
        const auto clip = g.getClipBounds();

        for (std::size_t i = 0; i < rows.size(); ++i)
        {
            const auto& row = rows[i];
            if (! row.bounds.intersects (clip))
                continue;
            const auto isActive = o.active == i;
            if (isActive)
            {
                g.setColour (accent.withAlpha (0.16f));
                g.fillRoundedRectangle (row.bounds.toFloat(), 8.0f);
            }
            const auto colour = isActive || o.combined || ! o.synced ? text : secondary;
            if (row.time.isNotEmpty())
            {
                g.setColour (isActive ? ink : secondary);
                g.setFont (timeFont());
                g.drawText (row.time,
                            juce::Rectangle<float> ((float) row.bounds.getX() + rowPaddingH, (float) row.bounds.getY(),
                                                    timeWidth, (float) row.bounds.getHeight()),
                            juce::Justification::centredRight, false);
            }
            if (row.words.empty())
            {
                // A TextLayout keeps the colours it was built with: build it with the row's colour.
                juce::AttributedString attributed;
                const auto& line = o.lines[i];
                attributed.append (line.text.empty() && o.synced ? juce::String::fromUTF8 ("♪") : utf8 (line.text), font, colour);
                attributed.setWordWrap (juce::AttributedString::byWord);
                juce::TextLayout layout;
                layout.createLayout (attributed, row.wrapWidth);
                const auto textHeight = std::max (layout.getHeight(), font.getHeight());
                const auto top = (float) row.bounds.getCentreY() - textHeight / 2;
                layout.draw (g, { row.textOrigin.x, top, row.wrapWidth, textHeight });
            }
            else
            {
                for (const auto& word : row.words)
                {
                    const auto x = row.textOrigin.x + word.position.x;
                    const auto y = row.textOrigin.y + word.position.y;
                    g.setColour (ink);
                    g.setFont (chordFont);
                    g.drawText (word.chords, juce::Rectangle<float> (x, y, word.width + 2, chordFont.getHeight()),
                                juce::Justification::centredLeft, false);
                    g.setColour (colour);
                    g.setFont (font);
                    g.drawText (word.text,
                                juce::Rectangle<float> (x, y + chordFont.getHeight() + 1, word.width + 2, font.getHeight()),
                                juce::Justification::centredLeft, false);
                }
            }
        }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto row = rowAt (e.getPosition());
        setMouseCursor (row && owner.canActivate (*row) ? juce::MouseCursor::PointingHandCursor
                                                        : juce::MouseCursor::NormalCursor);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mouseWasDraggedSinceMouseDown())
            return;
        if (const auto row = rowAt (e.getPosition()))
            owner.activate (*row);
    }

    std::optional<std::size_t> rowAt (juce::Point<int> point) const
    {
        for (std::size_t i = 0; i < rows.size(); ++i)
            if (rows[i].bounds.contains (point))
                return i;
        return std::nullopt;
    }

    std::vector<Row> rows;

private:
    LyricsReader& owner;
    std::vector<std::unique_ptr<accessibility::Element>> elements;
};

//==============================================================================
LyricsReader::LyricsReader (app::AppController& c, std::vector<Lyrics::Line> r, bool isSynced, bool isCombined)
    : controller (c), lines (std::move (r)), synced (isSynced), combined (isCombined)
{
    setComponentID ("lyricsReader");
    focusMode = controller.focusMode();
    content = std::make_unique<Content> (*this);
    scroller.setViewedComponent (content.get(), false);
    scroller.setScrollBarsShown (true, false);
    addAndMakeVisible (scroller);

    followButton.setComponentID ("autoScroll");
    Theme::setStyle (followButton, Theme::switchStyle); // .toggleStyle(.switch).controlSize(.small)
    followButton.setToggleState (true, juce::dontSendNotification);
    followButton.onClick = [this] {
        if (follows())
            scrollToActive();
    };
    addChildComponent (followButton);
    followButton.setVisible (synced);

    relabel();
    content->layoutRows (300);
    controller.addListener (this);
    gc::Localization::shared().addListener (this);
    startTimerHz (10);
}

LyricsReader::~LyricsReader()
{
    gc::Localization::shared().removeListener (this);
    controller.removeListener (this);
}

bool LyricsReader::canActivate (std::size_t row) const
{
    return row < lines.size() && lines[row].start.has_value() && *lines[row].start < controller.engine().duration();
}

void LyricsReader::activate (std::size_t row)
{
    if (! canActivate (row))
        return;
    const auto start = *lines[row].start;
    if (const auto& loop = controller.loop(); loop && ! loop->contains (start))
        controller.setLoop (std::nullopt);
    controller.seek (start);
    refresh();
}

void LyricsReader::setFollow (bool follow)
{
    followButton.setToggleState (follow, juce::dontSendNotification);
    if (follow)
        scrollToActive();
}

juce::Rectangle<int> LyricsReader::rowBounds (std::size_t row) const
{
    return row < content->rows.size() ? content->rows[row].bounds : juce::Rectangle<int>();
}

std::optional<std::size_t> LyricsReader::rowAt (juce::Point<int> contentPoint) const { return content->rowAt (contentPoint); }

juce::String LyricsReader::hint() const
{
    if (! synced)
        return gc::tr ("Plain text · Add LRC timestamps to sync lines.");
    return combined ? gc::tr ("Approximate chord positions") : gc::tr ("Click a line to jump to it.");
}

int LyricsReader::preferredHeight() const { return headerHeight + FocusMetrics::of (controller).lyricsHeight; }

void LyricsReader::refresh()
{
    const auto index = controller.engine().lyricIndex (lines);
    if (combined)
        repaint (getLocalBounds().removeFromTop (headerHeight)); // the current chord
    if (index == active)
        return;
    const auto previous = active;
    active = index;
    for (auto row : { previous, active })
        if (row)
            content->repaint (rowBounds (*row));
    content->updateSelection();
    if (follows())
        scrollToActive();
}

void LyricsReader::scrollToActive()
{
    const auto row = rowBounds (active.value_or (0));
    const auto viewHeight = scroller.getMaximumVisibleHeight();
    const auto maxY = std::max (0, content->getHeight() - viewHeight);
    scroller.setViewPosition (0, juce::jlimit (0, maxY, row.getCentreY() - viewHeight / 2));
}

void LyricsReader::timerCallback() { refresh(); }

void LyricsReader::appControllerChanged()
{
    if (controller.focusMode() != focusMode)
    {
        focusMode = controller.focusMode();
        resized();
    }
}

void LyricsReader::languageChanged()
{
    relabel();
    repaint();
}

void LyricsReader::relabel()
{
    followButton.setButtonText (gc::tr ("Auto-scroll"));
    if (content != nullptr)
        content->updateElements(); // "Instrumental" for empty lines
}

void LyricsReader::lookAndFeelChanged()
{
    followButton.setColour (juce::ToggleButton::textColourId, Theme::colour (*this, secondaryTextColourId));
}

void LyricsReader::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop (headerHeight);
    if (synced)
    {
        const auto width = juce::GlyphArrangement::getStringWidthInt (Typography::font (TextStyle::body),
                                                                     followButton.getButtonText())
                           + 40;
        followButton.setBounds (header.removeFromRight (width).withSizeKeepingCentre (width, 18));
    }
    scroller.setBounds (area);
    content->layoutRows (std::max (1, scroller.getMaximumVisibleWidth()));
    if (follows())
        scrollToActive();
}

void LyricsReader::paint (juce::Graphics& g)
{
    auto header = getLocalBounds().removeFromTop (headerHeight).toFloat();
    if (synced)
        header.removeFromRight ((float) followButton.getWidth() + 8);
    if (combined)
    {
        if (const auto& analysis = controller.analysis())
        {
            const auto cue = controller.engine().chordGuide (*analysis, controller.transposition());
            const auto name = cue.current ? (cue.current->isUncertain ? juce::String::fromUTF8 ("≈") : juce::String())
                                                + utf8 (cue.current->chord.name())
                                          : juce::String::fromUTF8 ("–");
            const auto font = juce::Font (juce::FontOptions (22.0f, juce::Font::bold));
            const auto width = std::max (44.0f, juce::GlyphArrangement::getStringWidth (font, name) + 4);
            g.setColour (Theme::colour (*this, inkColourId));
            g.setFont (font);
            g.drawText (name, header.removeFromLeft (width), juce::Justification::centredLeft, false);
            header.removeFromLeft (8);
            if (cue.current)
                if (const auto reading = cue.current->chord.secondaryName (gc::Localization::shared().language().toStdString()))
                {
                    const auto readingFont = Typography::font (TextStyle::body);
                    const auto text = utf8 (*reading);
                    const auto readingWidth = juce::GlyphArrangement::getStringWidth (readingFont, text) + 4;
                    g.setColour (Theme::colour (*this, secondaryTextColourId));
                    g.setFont (readingFont);
                    g.drawText (text, header.removeFromLeft (readingWidth), juce::Justification::centredLeft, true);
                    header.removeFromLeft (8);
                }
        }
    }
    g.setColour (Theme::colour (*this, secondaryTextColourId));
    g.setFont (Typography::font (TextStyle::body));
    g.drawText (hint(), header, juce::Justification::centredLeft, true);
}
} // namespace gc::gui
