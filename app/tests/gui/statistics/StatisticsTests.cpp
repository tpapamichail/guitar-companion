// Practice statistics view (StudioViews.swift `StatisticsView`).
#include <catch2/catch_test_macros.hpp>

#include "gc/gui/library/Statistics.h"
#include "gui/lyrics/PracticeFixture.h"

using namespace gc;
using namespace gc::gui;
using namespace gc::test;

namespace
{
PracticeStats statsWithDays (std::vector<double> seconds)
{
    const auto calendar = Calendar::fixedOffset (0, 2);
    const auto now = calendar.date (2026, 12, 19, 12);
    std::vector<PracticeSession> sessions;
    for (std::size_t i = 0; i < seconds.size(); ++i)
        if (seconds[i] > 0)
            sessions.push_back (PracticeSession::make (Uuid::random(), calendar.addingDays (now, (int) i - 6), seconds[i]));
    return PracticeStats (sessions, now, calendar);
}
} // namespace

TEST_CASE ("Practice durations and streaks read like the Swift app", "[gui][statistics]")
{
    ScopedLanguage english ("en");
    CHECK (formatPracticeDuration (12) == "12 sec");
    CHECK (formatPracticeDuration (0.4) == "1 sec");
    CHECK (formatPracticeDuration (0) == "0 min");
    CHECK (formatPracticeDuration (300) == "5 min");
    CHECK (formatPracticeDuration (3900) == "1 h 5 min");
    CHECK (formatStreak (1) == "1 day");
    CHECK (formatStreak (4) == "4 days");
    ScopedLanguage greek ("el");
    CHECK (formatPracticeDuration (300) == juce::String::fromUTF8 ("5 λεπ."));
    CHECK (formatStreak (1) == juce::String::fromUTF8 ("1 ημέρα"));
}

TEST_CASE ("Weekday labels follow the calendar's time zone and the app language", "[gui][statistics]")
{
    const auto utc = Calendar::fixedOffset (0, 2);
    const auto monday = utc.date (2026, 12, 14, 12);
    {
        ScopedLanguage english ("en");
        CHECK (weekdayAbbreviation (monday, utc) == "Mon");
        CHECK (weekdayAbbreviation (utc.addingDays (monday, 6), utc) == "Sun");
    }
    // 23:30 UTC on Monday is already Tuesday at UTC+2.
    const auto late = utc.date (2026, 12, 14, 23, 30);
    ScopedLanguage greek ("el");
    CHECK (weekdayAbbreviation (late, Calendar::fixedOffset (7200, 2)) == juce::String::fromUTF8 ("Τρί"));
}

TEST_CASE ("The chart uses seconds for short practice and nice minute ticks otherwise", "[gui][statistics]")
{
    ScopedLanguage english ("en");
    const auto shortDays = PracticeChartScale::make (statsWithDays ({ 0, 0, 0, 0, 0, 0, 45 }));
    CHECK (shortDays.useSeconds);
    CHECK (shortDays.unit == "Seconds");
    CHECK (shortDays.ticks == std::vector<double> { 0, 20, 40, 60 });
    CHECK (shortDays.maximum == 60);
    CHECK (shortDays.label (20) == "20");

    const auto longer = PracticeChartScale::make (statsWithDays ({ 0, 30, 0, 0, 90, 0, 0 }));
    CHECK_FALSE (longer.useSeconds);
    CHECK (longer.unit == "Minutes");
    CHECK (longer.ticks == std::vector<double> { 0, 0.5, 1, 1.5 });
    CHECK (longer.decimals == 1);
    CHECK (longer.value (PracticeStats::Day { {}, 90 }) == 1.5);
    {
        ScopedLanguage greek ("el");
        CHECK (longer.label (0.5) == "0,5");
    }

    const auto empty = PracticeChartScale::make (statsWithDays ({}));
    CHECK (empty.useSeconds);
    CHECK (empty.maximum > 0);
    CHECK (empty.ticks.front() == 0);
}

TEST_CASE ("The statistics view reads the library's practice sessions", "[gui][statistics]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    f.recordSessions();
    StatisticsView view (f.app());
    view.setSize (900, 700);
    view.refresh();
    REQUIRE (view.stats().has_value());
    CHECK (view.stats()->totalSeconds == (25 + 12 + 40 + 8) * 60);
    CHECK (view.stats()->streakDays >= 2);
    REQUIRE_FALSE (view.stats()->topSongs.empty());
    CHECK (view.topSongTitles().front() == "Funk Practice");

    // New sessions show up when the view is refreshed.
    f.app().manager().store().record (PracticeSession::make (f.song.id, Date::now(), 60));
    view.refresh();
    CHECK (view.stats()->totalSeconds == (25 + 12 + 40 + 8 + 1) * 60);
}

TEST_CASE ("Deleted songs keep their practice time under a placeholder title", "[gui][statistics]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    const auto gone = Uuid::random();
    StatisticsView view (f.app(), [&] {
        return PracticeStats ({ PracticeSession::make (gone, Date::now(), 600), PracticeSession::make (f.song.id, Date::now(), 60) },
                              Date::now());
    });
    view.refresh();
    CHECK (view.topSongTitles() == std::vector<juce::String> { "Deleted song", "Funk Practice" });
}

TEST_CASE ("The statistics refresh when the view is shown and while selected", "[gui][statistics]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    int reads = 0;
    StatisticsView view (f.app(), [&] {
        ++reads;
        return PracticeStats ({}, Date::now());
    });
    view.setVisible (false);
    const auto initial = reads;
    view.setVisible (true);
    CHECK (reads == initial + 1);

    f.app().setSidebarSelection (app::SidebarItem::statistics());
    CHECK (reads >= initial + 2);
    const auto selected = reads;
    f.app().setSidebarSelection (app::SidebarItem::forSection (LibrarySection::all));
    f.app().seek (3);
    CHECK (reads == selected);
}
