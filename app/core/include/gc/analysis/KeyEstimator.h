#pragma once

#include "gc/analysis/Chromagram.h"
#include "gc/analysis/MusicTheory.h"

#include <span>

namespace gc
{
struct KeyEstimate
{
    MusicalKey key;
    /** 0…1: probability-like share of the best key against all 24. */
    double confidence = 0;
};

/** Krumhansl–Kessler key profiles correlated with the song's average chroma
    (port of KeyEstimator.swift). */
struct KeyEstimator
{
    static KeyEstimate estimate (std::span<const float> signal, double sampleRate);
    static KeyEstimate estimate (const Chromagram& chroma);
};
} // namespace gc
