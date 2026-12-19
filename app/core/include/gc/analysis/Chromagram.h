#pragma once

#include <optional>
#include <set>
#include <span>
#include <vector>

namespace gc
{
/** Pitch-class energy over time from a long-window spectrum (port of
    `Chromagram` in KeyEstimator.swift). */
struct Chromagram
{
    Chromagram (std::span<const float> signal, double sampleRate);

    /** One 12-element vector per frame (not normalised). */
    std::vector<std::vector<float>> frames;
    /** Frame centres, in seconds. */
    std::vector<double> times;
    /** Pitch class of each frame's lowest clear peak below middle C. */
    std::vector<std::optional<int>> bassNotes;
    /** Pitch classes with evidence below middle C, before octave folding. */
    std::vector<std::set<int>> lowNotes;
    double hopSeconds = 0;
    /** Common tuning offset of the track in semitones (−0.5…0.5; 0 when the
        peaks disagree, i.e. A440). */
    double tuning = 0;
};
} // namespace gc
