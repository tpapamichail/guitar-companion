#include "gc/domain/PracticeStats.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <map>

#if defined(__APPLE__)
    #include <CoreFoundation/CoreFoundation.h>
#elif defined(_WIN32)
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #include <windows.h>
#elif defined(__GLIBC__)
    #include <langinfo.h>
    #include <locale.h>
#endif

namespace gc
{
namespace
{
    constexpr double secondsPerDay = 86400;

    /** Days since 1970-01-01 of a proleptic Gregorian date (H. Hinnant's algorithm). */
    long long daysFromCivil (long long year, int month, int day)
    {
        year -= month <= 2 ? 1 : 0;
        const long long era = (year >= 0 ? year : year - 399) / 400;
        const long long yearOfEra = year - era * 400;
        const long long dayOfYear = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
        const long long dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
        return era * 146097 + dayOfEra - 719468;
    }

    int localUtcOffset (double unixSeconds)
    {
        const auto seconds = static_cast<std::time_t> (std::floor (unixSeconds));
        std::tm local {};
#if defined(_WIN32)
        if (localtime_s (&local, &seconds) != 0)
            return 0;
#else
        if (localtime_r (&seconds, &local) == nullptr)
            return 0;
#endif
        const auto localAsUtc = daysFromCivil (local.tm_year + 1900LL, local.tm_mon + 1, local.tm_mday) * 86400LL
                              + local.tm_hour * 3600LL + local.tm_min * 60LL + local.tm_sec;
        return static_cast<int> (localAsUtc - static_cast<long long> (seconds));
    }

    int localeFirstWeekday()
    {
#if defined(__APPLE__)
        int weekday = 1;
        if (auto calendar = CFCalendarCopyCurrent())
        {
            weekday = static_cast<int> (CFCalendarGetFirstWeekday (calendar));
            CFRelease (calendar);
        }
        return weekday;
#elif defined(_WIN32)
        wchar_t value[4] = {};
        if (GetLocaleInfoEx (LOCALE_NAME_USER_DEFAULT, LOCALE_IFIRSTDAYOFWEEK, value, 4) > 0 && value[0] >= L'0'
            && value[0] <= L'6')
            return (value[0] - L'0' + 1) % 7 + 1; // 0 = Monday … 6 = Sunday
        return 1;
#elif defined(__GLIBC__)
        int weekday = 1;
        if (auto locale = newlocale (LC_TIME_MASK, "", static_cast<locale_t> (nullptr)))
        {
            union
            {
                const char* string;
                unsigned int word;
            } weekOneFirstDay {};
            weekOneFirstDay.string = nl_langinfo_l (_NL_TIME_WEEK_1STDAY, locale);
            const int base = weekOneFirstDay.word == 19971201u ? 2 : 1; // a Monday or a Sunday
            const int first = nl_langinfo_l (_NL_TIME_FIRST_WEEKDAY, locale)[0];
            if (first >= 1 && first <= 7)
                weekday = (base - 1 + first - 1) % 7 + 1;
            freelocale (locale);
        }
        return weekday;
#else
        return 1;
#endif
    }
} // namespace

Calendar Calendar::current() { return { localUtcOffset, localeFirstWeekday() }; }

Calendar Calendar::fixedOffset (int secondsEastOfUTC, int weekday)
{
    return { [secondsEastOfUTC] (double) { return secondsEastOfUTC; }, weekday };
}

namespace
{
    /** The instant whose local wall-clock time, as Unix-style seconds, is `local`. */
    Date instantOfLocal (const Calendar& calendar, double local)
    {
        auto guess = local - calendar.utcOffset (local);
        guess = local - calendar.utcOffset (guess);
        return Date::fromUnix (guess);
    }

    double localSeconds (const Calendar& calendar, Date date)
    {
        const auto unix = date.unixSeconds();
        return unix + calendar.utcOffset (unix);
    }
} // namespace

Date Calendar::date (int year, int month, int day, int hour, int minute, double second) const
{
    const auto local = static_cast<double> (daysFromCivil (year, month, day)) * secondsPerDay + hour * 3600.0
                     + minute * 60.0 + second;
    return instantOfLocal (*this, local);
}

Date Calendar::startOfDay (Date date) const
{
    return instantOfLocal (*this, std::floor (localSeconds (*this, date) / secondsPerDay) * secondsPerDay);
}

Date Calendar::addingDays (Date date, int days) const
{
    return instantOfLocal (*this, localSeconds (*this, date) + days * secondsPerDay);
}

Date Calendar::startOfWeek (Date date) const
{
    const auto dayStart = startOfDay (date);
    const auto days = static_cast<long long> (std::floor (localSeconds (*this, dayStart) / secondsPerDay + 0.5));
    const auto weekday = static_cast<int> (((days + 4) % 7 + 7) % 7) + 1; // 1970-01-01 was a Thursday
    const auto back = (weekday - firstWeekday + 7) % 7;
    return startOfDay (addingDays (dayStart, -back));
}

PracticeSession PracticeSession::make (std::optional<Uuid> songID, Date start, double seconds, Uuid id)
{
    return { id, songID, start, seconds };
}

std::optional<PracticeSession> PracticeTracker::playbackStarted (Uuid song, Date date)
{
    std::optional<PracticeSession> closed;
    const bool pausedTooLong = lastActivity && date.secondsSince (*lastActivity) > maximumPause;
    if (start && (songID != song || pausedTooLong))
        closed = finish (date);
    if (! start)
    {
        start = date;
        songID = song;
        seconds = 0;
    }
    if (! playingSince)
        playingSince = date;
    lastActivity = date;
    return closed;
}

void PracticeTracker::playbackStopped (Date date)
{
    if (! playingSince)
        return;
    seconds += std::max (0.0, date.secondsSince (*playingSince));
    playingSince.reset();
    lastActivity = date;
}

std::optional<PracticeSession> PracticeTracker::finish (Date date)
{
    playbackStopped (date);
    const auto finished = *this;
    *this = PracticeTracker();
    if (! finished.start || finished.seconds < minimumSeconds)
        return std::nullopt;
    return PracticeSession::make (finished.songID, *finished.start, finished.seconds);
}

PracticeStats::PracticeStats (const std::vector<PracticeSession>& sessions, Date now, const Calendar& calendar)
{
    std::map<Date, double> perDay;
    for (const auto& s : sessions)
    {
        perDay[calendar.startOfDay (s.start)] += s.seconds;
        totalSeconds += s.seconds;
    }
    const auto secondsOn = [&perDay] (Date day)
    {
        const auto found = perDay.find (day);
        return found != perDay.end() ? found->second : 0.0;
    };

    const auto weekStart = calendar.startOfWeek (now);
    for (const auto& s : sessions)
        if (s.start >= weekStart && s.start <= now)
            thisWeekSeconds += s.seconds;

    const auto today = calendar.startOfDay (now);
    for (int back = 6; back >= 0; --back)
    {
        const auto date = calendar.addingDays (today, -back);
        lastDays.push_back ({ date, secondsOn (date) });
    }

    auto cursor = secondsOn (today) > 0 ? today : calendar.addingDays (today, -1);
    while (secondsOn (cursor) > 0)
    {
        ++streakDays;
        cursor = calendar.addingDays (cursor, -1);
    }

    std::map<Uuid, double> perSong;
    for (const auto& s : sessions)
        if (s.songID)
            perSong[*s.songID] += s.seconds;
    for (const auto& [id, total] : perSong)
        topSongs.push_back ({ id, total });
    // Longest first; ties by the upper-case id string (Swift tuple comparison).
    std::sort (topSongs.begin(), topSongs.end(), [] (const SongTotal& a, const SongTotal& b)
               {
                   if (a.seconds > b.seconds || b.seconds > a.seconds)
                       return a.seconds > b.seconds;
                   return a.songID.upperString() < b.songID.upperString();
               });
    if (topSongs.size() > 5)
        topSongs.resize (5);
}

PracticeDuration PracticeDuration::fromSeconds (double seconds)
{
    if (seconds > 0 && std::round (seconds) < 60)
        return ofSeconds (std::max (1, static_cast<int> (std::round (seconds))));
    const auto minutes = std::max (0, static_cast<int> (std::round (seconds / 60)));
    return minutes < 60 ? ofMinutes (minutes) : ofHours (minutes / 60, minutes % 60);
}
} // namespace gc
