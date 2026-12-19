#include "gc/domain/LoopRegion.h"

#include <algorithm>

namespace gc
{
std::optional<LoopRegion> LoopRegion::make (double start, double end)
{
    if (! (start >= 0) || ! (end - start >= minimumDuration))
        return std::nullopt;
    return LoopRegion (start, end);
}

std::optional<LoopRegion> LoopRegion::moving (Edge edge, double time, double songDuration) const
{
    switch (edge)
    {
        case Edge::start: return make (std::max (0.0, std::min (time, endTime - minimumDuration)), endTime);
        case Edge::end: return make (startTime, std::min (songDuration, std::max (time, startTime + minimumDuration)));
    }
    return std::nullopt;
}
} // namespace gc
