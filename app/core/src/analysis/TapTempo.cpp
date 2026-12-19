#include "gc/analysis/TapTempo.h"

namespace gc
{
std::optional<double> TapTempo::tap (double time)
{
    if (! taps.empty() && (time - taps.back() > resetAfter || time <= taps.back()))
        taps.clear();
    taps.push_back (time);
    if (taps.size() > static_cast<size_t> (window))
        taps.erase (taps.begin(), taps.end() - window);
    if (taps.size() < 3)
        return std::nullopt;
    const double interval = (taps.back() - taps.front()) / static_cast<double> (taps.size() - 1);
    return 60 / interval;
}
} // namespace gc
