#include "gc/gui/library/Statistics.h"
#include "gc/gui/Typography.h"

#include "gc/gui/Accessibility.h"
#include "gc/gui/Theme.h"
#include "gc/gui/lyrics/LocalizedNumber.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <tuple>

#ifndef GC_TR_NOOP
    #define GC_TR_NOOP(text) text
#endif

namespace gc::gui
{
juce::String formatPracticeDuration (double seconds)
{
    const auto d = PracticeDuration::fromSeconds (seconds);
    switch (d.unit)
    {
        case PracticeDuration::Unit::seconds: return gc::tr ("{1} sec", d.value);
        case PracticeDuration::Unit::minutes: return gc::tr ("{1} min", d.value);
        case PracticeDuration::Unit::hours: break;
    }
    return gc::tr ("{1} h {2} min", d.value, d.minutes);
}

juce::String formatStreak (int days) { return days == 1 ? gc::tr ("1 day") : gc::tr ("{1} days", days); }

juce::String weekdayAbbreviation (Date date, const Calendar& calendar)
{
    static const char* const names[] = { GC_TR_NOOP ("Sun"), GC_TR_NOOP ("Mon"), GC_TR_NOOP ("Tue"), GC_TR_NOOP ("Wed"),
                                         GC_TR_NOOP ("Thu"), GC_TR_NOOP ("Fri"), GC_TR_NOOP ("Sat") };
    const auto unix = date.unixSeconds();
    const auto local = unix + calendar.utcOffset (unix);
    const auto days = (long long) std::floor (local / 86400.0);
    const auto weekday = (int) (((days + 4) % 7 + 7) % 7); // 1970-01-01 was a Thursday
    return gc::tr (names[weekday]);
}

PracticeChartScale PracticeChartScale::make (const PracticeStats& stats)
{
    PracticeChartScale scale;
    scale.useSeconds = std::all_of (stats.lastDays.begin(), stats.lastDays.end(),
                                    [] (const PracticeStats::Day& day) { return day.seconds < 60; });
    scale.unit = scale.useSeconds ? gc::tr ("Seconds") : gc::tr ("Minutes");
    double largest = 0;
    for (const auto& day : stats.lastDays)
        largest = std::max (largest, scale.value (day));
    if (largest <= 0)
        largest = 1;

    // About four "nice" steps (1, 2, 2.5 or 5 × 10ⁿ) from zero.
    const auto raw = largest / 4;
    const auto magnitude = std::pow (10.0, std::floor (std::log10 (raw)));
    auto step = magnitude * 10;
    for (auto factor : { 1.0, 2.0, 2.5, 5.0 })
        if (factor * magnitude >= raw * (1 - 1e-9))
        {
            step = factor * magnitude;
            break;
        }
    scale.decimals = 0;
    while (scale.decimals < 4)
    {
        const auto scaled = step * std::pow (10.0, scale.decimals);
        if (std::abs (scaled - std::round (scaled)) < 1e-6)
            break;
        ++scale.decimals;
    }
    const auto count = (int) std::ceil (largest / step - 1e-9);
    const auto unit = std::pow (10.0, scale.decimals);
    for (int i = 0; i <= count; ++i)
        scale.ticks.push_back (std::round (i * step * unit) / unit);
    scale.maximum = scale.ticks.back();
    return scale;
}

juce::String PracticeChartScale::label (double tick) const { return localizedDecimal (tick, decimals); }

//==============================================================================
/** Everything below the scroll view: painted, no child components. */
class StatisticsView::Content final : public juce::Component
{
public:
    explicit Content (StatisticsView& o) : owner (o) { setInterceptsMouseClicks (false, false); }

    static constexpr float padding = 24, maxWidth = 860, tileHeight = 80, chartHeight = 200, panelPadding = 20,
                           rowHeight = 24, sectionSpacing = 22, titleHeight = 40;

    int heightFor (int) const
    {
        const auto rows = owner.current ? std::max<std::size_t> (1, owner.current->topSongs.size()) : 1;
        const auto chartPanel = panelPadding * 2 + 24 + 10 + chartHeight;
        const auto songsPanel = panelPadding * 2 + 24 + 10 + (float) rows * rowHeight;
        return (int) std::ceil (padding * 2 + titleHeight + sectionSpacing + tileHeight + sectionSpacing + chartPanel
                                + sectionSpacing + songsPanel + sectionSpacing + 16);
    }

    /** Where paint draws each part (also where the screen-reader elements sit). */
    struct Layout
    {
        juce::Rectangle<float> title, chart, chartPlot, songs, footer;
        std::array<juce::Rectangle<float>, 3> tiles;
        std::vector<juce::Rectangle<float>> songRows;
    };

    Layout layout() const
    {
        Layout l;
        auto area = getLocalBounds().toFloat().reduced (padding);
        area = area.withSizeKeepingCentre (std::min (area.getWidth(), maxWidth - padding * 2), area.getHeight());
        l.title = area.removeFromTop (titleHeight);
        area.removeFromTop (sectionSpacing);
        auto tiles = area.removeFromTop (tileHeight);
        const auto tileWidth = (tiles.getWidth() - 32) / 3;
        for (auto& tile : l.tiles)
        {
            tile = tiles.removeFromLeft (tileWidth);
            tiles.removeFromLeft (16);
        }
        area.removeFromTop (sectionSpacing);
        l.chart = area.removeFromTop (panelPadding * 2 + 24 + 10 + chartHeight);
        l.chartPlot = l.chart.reduced (panelPadding).withTrimmedTop (34);
        area.removeFromTop (sectionSpacing);
        const auto titles = owner.topSongTitles();
        const auto rows = std::max<std::size_t> (1, titles.size());
        l.songs = area.removeFromTop (panelPadding * 2 + 24 + 10 + (float) rows * rowHeight);
        auto inner = l.songs.reduced (panelPadding).withTrimmedTop (34);
        for (std::size_t i = 0; i < titles.size(); ++i)
            l.songRows.push_back (inner.removeFromTop (rowHeight));
        area.removeFromTop (sectionSpacing);
        l.footer = area.removeFromTop (16);
        return l;
    }

    void resized() override { updateElements(); }

    /** Screen-reader elements for the painted parts: the tiles (title, value),
        the chart (one image valued with every day) and the song rows. */
    void updateElements()
    {
        using juce::AccessibilityRole;
        const PracticeStats empty ({}, Date::now());
        const auto& stats = owner.current ? *owner.current : empty;
        const auto l = layout();
        const std::array<std::tuple<const char*, juce::String, juce::String>, 3> tiles { {
            { "statistics.thisWeek", gc::tr ("This week"), formatPracticeDuration (stats.thisWeekSeconds) },
            { "statistics.streak", gc::tr ("Streak"), formatStreak (stats.streakDays) },
            { "statistics.allTime", gc::tr ("All time"), formatPracticeDuration (stats.totalSeconds) },
        } };
        if (tileElements.empty())
        {
            for (const auto& [id, title, value] : tiles)
                tileElements.push_back (add (id, AccessibilityRole::group));
            chartElement = add ("statistics.chart", AccessibilityRole::image);
        }
        for (std::size_t i = 0; i < tiles.size(); ++i)
        {
            tileElements[i]->setTitle (std::get<1> (tiles[i]));
            tileElements[i]->setValueText (std::get<2> (tiles[i]));
            tileElements[i]->setBounds (l.tiles[i].toNearestInt());
        }
        juce::StringArray days;
        const auto calendar = Calendar::current();
        for (const auto& day : stats.lastDays)
            days.add (weekdayAbbreviation (day.date, calendar) + ": " + formatPracticeDuration (day.seconds));
        chartElement->setTitle (gc::tr ("Last 7 days"));
        chartElement->setValueText (days.joinIntoString (", "));
        chartElement->setBounds (l.chart.toNearestInt());

        const auto titles = owner.topSongTitles();
        while (songElements.size() > titles.size())
        {
            removeChildComponent (songElements.back().get());
            songElements.pop_back();
        }
        for (std::size_t i = 0; i < titles.size(); ++i)
        {
            if (i == songElements.size())
                songElements.push_back (add ("statistics.song." + juce::String ((int) i), AccessibilityRole::listItem));
            songElements[i]->setTitle (titles[i]);
            songElements[i]->setValueText (formatPracticeDuration (stats.topSongs[i].seconds));
            songElements[i]->setBounds (l.songRows[i].toNearestInt());
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto& c = owner;
        const auto text = Theme::colour (c, primaryTextColourId);
        const auto secondary = Theme::colour (c, secondaryTextColourId);
        const auto panel = Theme::colour (c, panelBackgroundColourId);
        const auto separator = Theme::colour (c, separatorColourId);
        const auto accent = Theme::colour (c, accentColourId);

        auto area = getLocalBounds().toFloat().reduced (padding);
        area = area.withSizeKeepingCentre (std::min (area.getWidth(), maxWidth - padding * 2), area.getHeight());

        const auto card = [&] (juce::Rectangle<float> box) {
            g.setColour (panel);
            g.fillRoundedRectangle (box, Theme::corner);
            g.setColour (separator.withMultipliedAlpha (0.6f));
            g.drawRoundedRectangle (box.reduced (0.5f), Theme::corner, 1.0f);
        };

        g.setColour (text);
        g.setFont (Typography::font (TextStyle::largeTitle, FontWeight::semibold));
        g.drawText (gc::tr ("Practice Statistics"), area.removeFromTop (titleHeight), juce::Justification::centredLeft, true);
        area.removeFromTop (sectionSpacing);

        const PracticeStats empty ({}, Date::now());
        const auto& stats = c.current ? *c.current : empty;

        // Tiles.
        auto tiles = area.removeFromTop (tileHeight);
        const auto tileWidth = (tiles.getWidth() - 32) / 3;
        const std::pair<juce::String, juce::String> values[] = {
            { gc::tr ("This week"), formatPracticeDuration (stats.thisWeekSeconds) },
            { gc::tr ("Streak"), formatStreak (stats.streakDays) },
            { gc::tr ("All time"), formatPracticeDuration (stats.totalSeconds) },
        };
        for (const auto& [title, value] : values)
        {
            auto tile = tiles.removeFromLeft (tileWidth);
            tiles.removeFromLeft (16);
            card (tile);
            auto inner = tile.reduced (16);
            g.setColour (secondary);
            g.setFont (Typography::font (TextStyle::caption));
            g.drawText (title, inner.removeFromTop (16), juce::Justification::centredLeft, true);
            inner.removeFromTop (4);
            g.setColour (text);
            g.setFont (Typography::font (TextStyle::title, FontWeight::semibold));
            g.drawFittedText (value, inner.toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
        }
        area.removeFromTop (sectionSpacing);

        // Last 7 days.
        auto chartPanel = area.removeFromTop (panelPadding * 2 + 24 + 10 + chartHeight);
        card (chartPanel);
        auto inner = chartPanel.reduced (panelPadding);
        g.setColour (text);
        g.setFont (Typography::font (TextStyle::title3, FontWeight::semibold));
        g.drawText (gc::tr ("Last 7 days"), inner.removeFromTop (24), juce::Justification::centredLeft, true);
        inner.removeFromTop (10);
        paintChart (g, inner, stats, text, secondary, separator, accent);
        area.removeFromTop (sectionSpacing);

        // Most practised.
        const auto titles = c.topSongTitles();
        const auto rows = std::max<std::size_t> (1, titles.size());
        auto songs = area.removeFromTop (panelPadding * 2 + 24 + 10 + (float) rows * rowHeight);
        card (songs);
        inner = songs.reduced (panelPadding);
        g.setColour (text);
        g.setFont (Typography::font (TextStyle::title3, FontWeight::semibold));
        g.drawText (gc::tr ("Most practised"), inner.removeFromTop (24), juce::Justification::centredLeft, true);
        inner.removeFromTop (10);
        g.setFont (Typography::font (TextStyle::body));
        if (titles.empty())
        {
            g.setColour (secondary);
            g.drawText (gc::tr ("Play a song to start tracking your practice time."), inner.removeFromTop (rowHeight),
                        juce::Justification::centredLeft, true);
        }
        for (std::size_t i = 0; i < titles.size(); ++i)
        {
            auto row = inner.removeFromTop (rowHeight);
            const auto duration = formatPracticeDuration (stats.topSongs[i].seconds);
            g.setColour (secondary);
            g.drawText (duration, row.removeFromRight (120), juce::Justification::centredRight, true);
            g.setColour (text);
            g.drawText (titles[i], row, juce::Justification::centredLeft, true);
        }
        area.removeFromTop (sectionSpacing);

        g.setColour (secondary);
        g.setFont (Typography::font (TextStyle::caption));
        g.drawText (gc::tr ("Practice time counts only while a song is playing. It is stored on this computer."),
                    area.removeFromTop (16), juce::Justification::centredLeft, true);
    }

private:
    void paintChart (juce::Graphics& g, juce::Rectangle<float> area, const PracticeStats& stats, juce::Colour text,
                     juce::Colour secondary, juce::Colour separator, juce::Colour accent) const
    {
        const auto scale = PracticeChartScale::make (stats);
        g.setFont (Typography::font (TextStyle::caption));
        // Unit above the axis labels (trailing, like Swift Charts).
        g.setColour (secondary);
        g.drawText (scale.unit, area.removeFromTop (16), juce::Justification::centredRight, true);
        area.removeFromTop (4);
        auto labels = area.removeFromBottom (18);
        auto axis = area.removeFromRight (48);
        const auto plot = area;
        const auto yFor = [&] (double v) { return plot.getBottom() - (float) (v / scale.maximum) * plot.getHeight(); };

        for (auto tick : scale.ticks)
        {
            const auto y = yFor (tick);
            g.setColour (separator.withMultipliedAlpha (0.8f));
            g.drawHorizontalLine ((int) std::round (y), plot.getX(), plot.getRight() + 4);
            g.setColour (secondary);
            g.drawText (scale.label (tick), juce::Rectangle<float> (axis.getX() + 8, y - 8, axis.getWidth() - 8, 16),
                        juce::Justification::centredLeft, false);
        }

        const auto count = std::max<std::size_t> (1, stats.lastDays.size());
        const auto slot = plot.getWidth() / (float) count;
        const auto calendar = Calendar::current();
        for (std::size_t i = 0; i < stats.lastDays.size(); ++i)
        {
            const auto& day = stats.lastDays[i];
            const auto x = plot.getX() + slot * (float) i;
            const auto value = scale.value (day);
            if (value > 0)
            {
                const auto top = yFor (value);
                juce::Path bar;
                bar.addRoundedRectangle (x + slot * 0.15f, top, slot * 0.7f, plot.getBottom() - top, 4.0f, 4.0f, true, true,
                                         false, false);
                g.setColour (accent);
                g.fillPath (bar);
            }
            g.setColour (secondary);
            g.drawText (weekdayAbbreviation (day.date, calendar), juce::Rectangle<float> (x + 4, labels.getY(), slot, 18),
                        juce::Justification::centredLeft, false);
        }
        juce::ignoreUnused (text);
    }

    std::unique_ptr<accessibility::Element> add (const juce::String& id, juce::AccessibilityRole role)
    {
        auto element = std::make_unique<accessibility::Element> (id, role);
        addAndMakeVisible (*element);
        return element;
    }

    StatisticsView& owner;
    std::vector<std::unique_ptr<accessibility::Element>> tileElements, songElements;
    std::unique_ptr<accessibility::Element> chartElement;
};

//==============================================================================
StatisticsView::StatisticsView (app::AppController& c, Source s) : controller (c), source (std::move (s))
{
    setComponentID ("statistics");
    if (! source)
        source = [this] {
            try
            {
                return PracticeStats (controller.manager().store().sessions(), Date::now());
            }
            catch (const std::exception&)
            {
                return PracticeStats ({}, Date::now());
            }
        };
    content = std::make_unique<Content> (*this);
    scroller.setViewedComponent (content.get(), false);
    scroller.setScrollBarsShown (true, false);
    addAndMakeVisible (scroller);
    controller.addListener (this);
    gc::Localization::shared().addListener (this);
    refresh();
}

StatisticsView::~StatisticsView()
{
    gc::Localization::shared().removeListener (this);
    controller.removeListener (this);
}

void StatisticsView::refresh()
{
    current = source();
    resized();
    content->updateElements();
    content->repaint();
}

std::vector<juce::String> StatisticsView::topSongTitles() const
{
    std::vector<juce::String> titles;
    if (! current)
        return titles;
    for (const auto& total : current->topSongs)
    {
        const auto song = controller.song (total.songID);
        titles.push_back (song ? juce::String::fromUTF8 (song->title.c_str()) : gc::tr ("Deleted song"));
    }
    return titles;
}

void StatisticsView::paint (juce::Graphics& g) { g.fillAll (Theme::colour (*this, windowBackgroundColourId)); }

void StatisticsView::resized()
{
    scroller.setBounds (getLocalBounds());
    const auto width = scroller.getMaximumVisibleWidth();
    content->setSize (std::max (width, 1), content->heightFor (width));
}

void StatisticsView::visibilityChanged()
{
    if (isVisible())
        refresh();
}

void StatisticsView::appControllerChanged()
{
    if (controller.showStatistics())
        refresh();
}

void StatisticsView::languageChanged()
{
    content->updateElements();
    content->repaint();
}
} // namespace gc::gui
