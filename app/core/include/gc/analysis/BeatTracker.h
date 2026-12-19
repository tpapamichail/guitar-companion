#pragma once

#include "gc/analysis/TempoEstimator.h"

#include <optional>
#include <span>

namespace gc
{
/** Track a changing pulse in the same smoothed onset envelope as the global
    tempo estimate (port of BeatTracker.swift). All periods and positions are in
    envelope frames until export. */
struct BeatTracker
{
    /** nullopt when the envelope has no reliable pulse. */
    static std::optional<TempoEstimate> track (std::span<const float> envelope, double fps, double offset,
                                               double duration);
};
} // namespace gc
