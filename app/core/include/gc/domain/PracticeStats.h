#pragma once

#include "gc/support/Warnings.h"

#include "gc/support/Date.h"
#include "gc/support/Uuid.h"

#include <functional>
#include <optional>
#include <vector>

GC_BEGIN_EXACT_FLOAT_COMPARE
namespace gc
{
/** The subset of Foundation's Calendar the statistics need: Gregorian days in
    a time zone and the locale's first weekday. Tests inject a fixed zone. */
struct Calendar
{
    /** Seconds east of UTC in effect at the given Unix time. */
    std::function<int (double unixSeconds)> utcOffset;
    /** 1 = Sunday … 7 = Saturday (Foundation's numbering). */
    int firstWeekday = 1;

    /** The user's time zone and first weekday from the OS locale. */
    static Calendar current();
    static Calendar fixedOffset (int secondsEastOfUTC, int firstWeekday);

    /** The instant of a local wall-clock time. */
    Date date (int year, int month, int day, int hour = 0, int minute = 0, double second = 0) const;
    Date startOfDay (Date date) const;
    /** Same wall-clock time `days` later (Calendar.date(byAdding: .day, …)). */
    Date addingDays (Date date, int days) const;
    /** Start of the week (by `firstWeekday`) containing `date`. */
    Date startOfWeek (Date date) const;
};

/** Time spent playing one song in one sitting. */
struct PracticeSession
{
    Uuid id;
    /** nullopt when the song has since been deleted or for practice without a song. */
    std::optional<Uuid> songID;
    Date start;
    /** Seconds the transport was actually playing. */
    double seconds = 0;

    static PracticeSession make (std::optional<Uuid> songID, Date start, double seconds, Uuid id = Uuid::random());

    friend bool operator== (const PracticeSession&, const PracticeSession&) = default;
};

/** Turns transport events into practice sessions. */
class PracticeTracker
{
public:
    /** Sessions shorter than this are not worth recording. */
    static constexpr double minimumSeconds = 10;
    /** A pause longer than this ends the session. */
    static constexpr double maximumPause = 30 * 60;

    /** Returns the session that this start closes, if any. */
    std::optional<PracticeSession> playbackStarted (Uuid song, Date date);
    void playbackStopped (Date date);
    /** Ends the current session (song closed, app quitting). */
    std::optional<PracticeSession> finish (Date date);

private:
    std::optional<Uuid> songID;
    std::optional<Date> start;
    std::optional<Date> playingSince;
    std::optional<Date> lastActivity;
    double seconds = 0;
};

/** Aggregates for the statistics screen. */
struct PracticeStats
{
    struct Day
    {
        Date date;
        double seconds = 0;
        friend bool operator== (const Day&, const Day&) = default;
    };
    struct SongTotal
    {
        Uuid songID;
        double seconds = 0;
        friend bool operator== (const SongTotal&, const SongTotal&) = default;
    };

    double totalSeconds = 0;
    double thisWeekSeconds = 0;
    /** The last seven days, oldest first, ending today. */
    std::vector<Day> lastDays;
    /** Consecutive days with practice, ending today or yesterday. */
    int streakDays = 0;
    /** Most practised songs, longest first (at most five). */
    std::vector<SongTotal> topSongs;

    PracticeStats (const std::vector<PracticeSession>& sessions, Date now, const Calendar& calendar = Calendar::current());
};

/** How a practice time is shown: never "0 minutes" for a short session. */
struct PracticeDuration
{
    enum class Unit
    {
        seconds,
        minutes,
        hours
    };

    Unit unit = Unit::minutes;
    int value = 0;
    /** Remaining minutes when `unit == hours`. */
    int minutes = 0;

    static PracticeDuration fromSeconds (double seconds);
    static PracticeDuration ofSeconds (int value) { return { Unit::seconds, value, 0 }; }
    static PracticeDuration ofMinutes (int value) { return { Unit::minutes, value, 0 }; }
    static PracticeDuration ofHours (int hours, int remainingMinutes) { return { Unit::hours, hours, remainingMinutes }; }

    friend bool operator== (const PracticeDuration&, const PracticeDuration&) = default;
};
} // namespace gc
GC_END_EXACT_FLOAT_COMPARE
