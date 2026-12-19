#include "gc/analysis/BeatMap.h"

#include <algorithm>

namespace gc
{
std::optional<BeatMap> BeatMap::make (std::span<const double> times, double shift)
{
    if (times.size() < 2)
        return std::nullopt;
    const auto first = std::find_if (times.begin(), times.end(), [shift] (double t) { return t + shift >= 0; });
    if (first == times.end())
        return std::nullopt;
    return BeatMap (times, shift, static_cast<int> (first - times.begin()));
}

double BeatMap::time (int index) const { return beatTimes[static_cast<size_t> (index)] + beatShift; }

int BeatMap::index (double position) const
{
    int low = startIndex, high = count();
    while (low < high)
    {
        const int middle = (low + high) / 2;
        if (time (middle) <= position + 1e-9)
            low = middle + 1;
        else
            high = middle;
    }
    return low - 1;
}

double BeatMap::bpm (double position) const
{
    const int first = std::min (count() - 2, std::max (startIndex, index (position)));
    const int last = std::min (count() - 1, first + 4);
    const auto at = [this] (int i) { return beatTimes[static_cast<size_t> (i)]; };
    return 60 * static_cast<double> (last - first) / (at (last) - at (first));
}

int BeatMap::nearestIndex (double position) const
{
    const int i = index (position);
    if (i < startIndex)
        return startIndex;
    if (i + 1 < count() && time (i + 1) - position < position - time (i))
        return i + 1;
    return i;
}
} // namespace gc
