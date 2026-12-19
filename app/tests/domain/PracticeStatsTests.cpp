// Port of PracticeStatsTests.swift (PracticeTrackerTests, PracticeStatsTests;
// PracticeSessionStoreTests belong to the library work package) and the
// PracticeDuration test of StudioExperienceTests.
//
// The Swift tests use Europe/Athens with Monday as the first weekday. All dates
// here (2026-03-01 … 03-11) fall before the DST change on 2026-03-29, so a fixed
// UTC+2 calendar is identical.
#include <catch2/catch_test_macros.hpp>

#include "gc/domain/PracticeStats.h"

using gc::Date;
using gc::PracticeSession;
using gc::PracticeStats;
using gc::PracticeTracker;
using gc::Uuid;

namespace
{
const auto calendar = gc::Calendar::fixedOffset (2 * 3600, 2);

/** 2026-03-11 (a Wednesday) at `hour`:00 Athens time, shifted by `days`. */
Date day (int days, int hour = 18)
{
    return calendar.addingDays (calendar.date (2026, 3, 11, hour), days);
}

std::vector<PracticeSession> sessions (Uuid a, Uuid b)
{
    return {
        PracticeSession::make (a, day (0), 600),          // Wed
        PracticeSession::make (b, day (0, 9), 300),       // Wed
        PracticeSession::make (a, day (-1), 1200),        // Tue
        PracticeSession::make (a, day (-2), 60),          // Mon
        PracticeSession::make (b, day (-4), 900),         // Sat (last week), streak broken on Sun
        PracticeSession::make (b, day (-10), 100),
    };
}

std::vector<PracticeSession> before (const std::vector<PracticeSession>& all, Date limit)
{
    std::vector<PracticeSession> result;
    for (const auto& s : all)
        if (s.start < limit)
            result.push_back (s);
    return result;
}
} // namespace

TEST_CASE ("Calendar: fixed offset days and weeks", "[domain][calendar]")
{
    const auto wednesday = calendar.date (2026, 3, 11, 18);
    CHECK (wednesday.unixSeconds() == 1773244800.0); // 2026-03-11T16:00:00Z
    CHECK (calendar.startOfDay (wednesday) == calendar.date (2026, 3, 11));
    CHECK (calendar.startOfDay (calendar.date (2026, 3, 11, 1)).unixSeconds() == 1773180000.0); // 2026-03-10T22:00:00Z
    CHECK (calendar.addingDays (wednesday, -10) == calendar.date (2026, 3, 1, 18));
    CHECK (calendar.startOfWeek (wednesday) == calendar.date (2026, 3, 9)); // Monday
    CHECK (gc::Calendar::fixedOffset (0, 1).startOfWeek (wednesday) == gc::Calendar::fixedOffset (0, 1).date (2026, 3, 8));
}

TEST_CASE ("Calendar: days keep their wall-clock time across a DST change", "[domain][calendar]")
{
    // Europe/Athens: UTC+2, UTC+3 from 2026-03-29T01:00:00Z.
    gc::Calendar athens;
    athens.firstWeekday = 2;
    athens.utcOffset = [] (double unix) { return unix >= 1774746000.0 ? 3 * 3600 : 2 * 3600; };
    const auto saturday = athens.date (2026, 3, 28, 18);
    CHECK (saturday.unixSeconds() == 1774713600.0);
    const auto sunday = athens.addingDays (saturday, 1);
    CHECK (sunday.secondsSince (saturday) == 23 * 3600);
    CHECK (athens.startOfDay (athens.addingDays (saturday, 2)).unixSeconds() == 1774818000.0); // 03-30 00:00 +3
}

TEST_CASE ("Calendar::current gives a usable local calendar", "[domain][calendar]")
{
    const auto local = gc::Calendar::current();
    CHECK (local.firstWeekday >= 1);
    CHECK (local.firstWeekday <= 7);
    const auto now = Date::now();
    const auto start = local.startOfDay (now);
    CHECK (start <= now);
    CHECK (now.secondsSince (start) < 25 * 3600);
}

TEST_CASE ("PracticeTracker: counts only playing time", "[domain][practicestats]")
{
    const auto song = Uuid::random();
    PracticeTracker tracker;
    tracker.playbackStarted (song, day (0));
    tracker.playbackStopped (day (0).adding (60));
    tracker.playbackStarted (song, day (0).adding (300));
    tracker.playbackStopped (day (0).adding (330));
    const auto session = tracker.finish (day (0).adding (400));
    REQUIRE (session.has_value());
    CHECK (session->songID == song);
    CHECK (session->seconds == 90);
    CHECK (session->start == day (0));
}

TEST_CASE ("PracticeTracker: switching songs closes the session", "[domain][practicestats]")
{
    const auto a = Uuid::random(), b = Uuid::random();
    PracticeTracker tracker;
    tracker.playbackStarted (a, day (0));
    const auto closed = tracker.playbackStarted (b, day (0).adding (45));
    REQUIRE (closed.has_value());
    CHECK (closed->songID == a);
    CHECK (closed->seconds == 45);
    const auto last = tracker.finish (day (0).adding (65));
    REQUIRE (last.has_value());
    CHECK (last->songID == b);
    CHECK (last->seconds == 20);
}

TEST_CASE ("PracticeTracker: ignores very short sessions", "[domain][practicestats]")
{
    PracticeTracker tracker;
    tracker.playbackStarted (Uuid::random(), day (0));
    CHECK_FALSE (tracker.finish (day (0).adding (5)).has_value());
    CHECK_FALSE (tracker.finish (day (0).adding (50)).has_value());
}

TEST_CASE ("PracticeTracker: a long pause starts a new session", "[domain][practicestats]")
{
    const auto song = Uuid::random();
    PracticeTracker tracker;
    tracker.playbackStarted (song, day (0));
    tracker.playbackStopped (day (0).adding (120));
    const auto closed = tracker.playbackStarted (song, day (0).adding (3600));
    REQUIRE (closed.has_value());
    CHECK (closed->seconds == 120);
    const auto next = tracker.finish (day (0).adding (3660));
    REQUIRE (next.has_value());
    CHECK (next->start == day (0).adding (3600));
}

TEST_CASE ("PracticeStats: summarises the week, days, streak and top songs", "[domain][practicestats]")
{
    const auto a = Uuid::random(), b = Uuid::random();
    const PracticeStats stats (sessions (a, b), day (0, 22), calendar);
    CHECK (stats.thisWeekSeconds == 600 + 300 + 1200 + 60);
    CHECK (stats.totalSeconds == 3160);
    CHECK (stats.streakDays == 3);
    REQUIRE (stats.lastDays.size() == 7);
    CHECK (stats.lastDays.back().seconds == 900);
    std::vector<double> perDay;
    for (const auto& d : stats.lastDays)
        perDay.push_back (d.seconds);
    CHECK (perDay == std::vector<double> { 0, 0, 900, 0, 60, 1200, 900 });
    REQUIRE (stats.topSongs.size() == 2);
    CHECK (stats.topSongs[0].songID == a);
    CHECK (stats.topSongs[1].songID == b);
    CHECK (stats.topSongs[0].seconds == 1860);
}

TEST_CASE ("PracticeStats: streak survives until the day ends", "[domain][practicestats]")
{
    const auto all = sessions (Uuid::random(), Uuid::random());
    // Nothing yet today: a streak ending yesterday still counts.
    const PracticeStats stats (before (all, day (0, 0)), day (0, 8), calendar);
    CHECK (stats.streakDays == 2);
    const PracticeStats broken (before (all, day (-1, 0)), day (0, 8), calendar);
    CHECK (broken.streakDays == 0);
}

TEST_CASE ("PracticeStats: empty history", "[domain][practicestats]")
{
    const PracticeStats stats ({}, day (0), calendar);
    CHECK (stats.totalSeconds == 0);
    CHECK (stats.streakDays == 0);
    CHECK (stats.topSongs.empty());
    for (const auto& d : stats.lastDays)
        CHECK (d.seconds == 0);
}

TEST_CASE ("PracticeStats: top songs are capped at five, ties by upper-case id", "[domain][practicestats]")
{
    std::vector<PracticeSession> many;
    std::vector<Uuid> ids;
    for (int i = 0; i < 7; ++i)
    {
        ids.push_back (Uuid::random());
        many.push_back (PracticeSession::make (ids.back(), day (0), 100));
    }
    const PracticeStats stats (many, day (0, 22), calendar);
    REQUIRE (stats.topSongs.size() == 5);
    for (std::size_t i = 1; i < stats.topSongs.size(); ++i)
        CHECK (stats.topSongs[i - 1].songID.upperString() < stats.topSongs[i].songID.upperString());
}

TEST_CASE ("StudioExperience: short sessions never show zero minutes", "[domain][practicestats]")
{
    using gc::PracticeDuration;
    CHECK (PracticeDuration::fromSeconds (0) == PracticeDuration::ofMinutes (0));
    CHECK (PracticeDuration::fromSeconds (11.6) == PracticeDuration::ofSeconds (12));
    CHECK (PracticeDuration::fromSeconds (59.9) == PracticeDuration::ofMinutes (1));
    CHECK (PracticeDuration::fromSeconds (112) == PracticeDuration::ofMinutes (2));
    CHECK (PracticeDuration::fromSeconds (3660) == PracticeDuration::ofHours (1, 1));
    CHECK (PracticeDuration::fromSeconds (0.2) == PracticeDuration::ofSeconds (1));
}
