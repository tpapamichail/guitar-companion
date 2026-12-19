#pragma once

#include "gc/app/AppController.h"
#include "gc/domain/PracticeStats.h"
#include "gc/support/Localization.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace gc::gui
{
/** "12 sec", "5 min", "1 h 5 min" (Swift `StatisticsView.duration`). */
juce::String formatPracticeDuration (double seconds);
/** "1 day" / "3 days". */
juce::String formatStreak (int days);
/** Abbreviated weekday of `date` in the calendar's time zone ("Mon", "Δευ"). */
juce::String weekdayAbbreviation (Date date, const Calendar& calendar);

/** The bar chart's y axis: seconds when every day is under a minute, else
    minutes, with "nice" ticks from zero (like Swift Charts' automatic axis). */
struct PracticeChartScale
{
    bool useSeconds = false;
    /** "Seconds" / "Minutes" (translated). */
    juce::String unit;
    /** Tick values in `unit`, from 0 to `maximum`. */
    std::vector<double> ticks;
    double maximum = 1;
    /** Digits after the decimal separator of the tick labels. */
    int decimals = 0;

    static PracticeChartScale make (const PracticeStats& stats);
    /** A day's bar value in the chart's unit. */
    double value (const PracticeStats::Day& day) const { return useSeconds ? day.seconds : day.seconds / 60; }
    juce::String label (double tick) const;
};

/** Practice statistics (StudioViews.swift `StatisticsView`): this week, streak,
    all time, a bar chart of the last seven days and the most practised songs.
    The sessions come from the library's `practice_sessions` table unless a
    source is given; they are read again when shown and when the controller
    changes while the statistics are selected. */
class StatisticsView final : public juce::Component,
                             private app::AppController::Listener,
                             private gc::Localization::Listener
{
public:
    using Source = std::function<PracticeStats()>;

    explicit StatisticsView (app::AppController& controller, Source source = {});
    ~StatisticsView() override;

    /** Reads the statistics again. */
    void refresh();
    const std::optional<PracticeStats>& stats() const { return current; }
    /** Song titles of the "Most practised" rows ("Deleted song" when gone). */
    std::vector<juce::String> topSongTitles() const;

    juce::Viewport& viewport() { return scroller; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

private:
    class Content;

    void appControllerChanged() override;
    void languageChanged() override;

    app::AppController& controller;
    Source source;
    std::optional<PracticeStats> current;
    std::unique_ptr<Content> content;
    juce::Viewport scroller;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StatisticsView)
};
} // namespace gc::gui
