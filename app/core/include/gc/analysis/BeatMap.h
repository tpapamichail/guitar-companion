#pragma once

#include <optional>
#include <span>

namespace gc
{
/** Detected beat times plus a constant shift. A constant shift preserves the
    drummer's timing when the user moves beat one.

    Non-owning: `times` must outlive the map (it views `SongAnalysis::detectedBeats`,
    so the playhead's per-frame binary search never copies the array). */
class BeatMap
{
public:
    /** nullopt for fewer than two beats or when no shifted beat is at or after zero. */
    static std::optional<BeatMap> make (std::span<const double> times, double shift);

    std::span<const double> times() const { return beatTimes; }
    double shift() const { return beatShift; }
    /** First index whose shifted time is not negative. */
    int start() const { return startIndex; }
    int count() const { return static_cast<int> (beatTimes.size()); }

    /** Shifted time of beat `index`. */
    double time (int index) const;
    /** Last beat at or before `position` (1e-9 tolerance); start() - 1 before the first beat. */
    int index (double position) const;
    /** Average up to four intervals ahead so the count-in leads into the upcoming
        phrase without amplifying single-hit timing fluctuations. */
    double bpm (double position) const;
    int nearestIndex (double position) const;

private:
    BeatMap (std::span<const double> times, double shift, int start)
        : beatTimes (times), beatShift (shift), startIndex (start) {}

    std::span<const double> beatTimes;
    double beatShift;
    int startIndex;
};
} // namespace gc
