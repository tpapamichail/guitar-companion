#pragma once

#include "gc/support/Warnings.h"

#include <optional>

GC_BEGIN_EXACT_FLOAT_COMPARE
namespace gc
{
/** An A–B practice loop, in seconds of song time. */
class LoopRegion
{
public:
    static constexpr double minimumDuration = 0.25;

    enum class Edge
    {
        start,
        end
    };

    /** nullopt when start < 0 or the loop is shorter than `minimumDuration`. */
    static std::optional<LoopRegion> make (double start, double end);
    /** Without validation, as Swift's synthesized decoder does for stored loops. */
    static LoopRegion unchecked (double start, double end) { return { start, end }; }

    double start() const { return startTime; }
    double end() const { return endTime; }
    double duration() const { return endTime - startTime; }
    bool contains (double time) const { return startTime <= time && time < endTime; }

    std::optional<LoopRegion> moving (Edge edge, double time, double songDuration) const;

    friend bool operator== (const LoopRegion&, const LoopRegion&) = default;

private:
    LoopRegion (double start, double end) : startTime (start), endTime (end) {}

    double startTime;
    double endTime;
};
} // namespace gc
GC_END_EXACT_FLOAT_COMPARE
