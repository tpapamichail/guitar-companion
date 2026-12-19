#pragma once

#include "gc/analysis/MusicTheory.h"

#include <array>
#include <optional>

namespace gc
{
/** One playable voicing in standard tuning, ordered from low E to high E. */
struct GuitarShape
{
    /** Swift `ClosedRange<Int>` of string indices. */
    struct StringRange
    {
        int lower = 0;
        int upper = 0;

        friend bool operator== (const StringRange&, const StringRange&) = default;
    };

    /** A muted string has no fret. Zero means an open string. */
    std::array<std::optional<int>, 6> frets;
    /** 1 = index, 2 = middle, 3 = ring, 4 = little finger. */
    std::array<std::optional<int>, 6> fingers;
    int firstFret = 1;
    std::optional<StringRange> barre;

    friend bool operator== (const GuitarShape&, const GuitarShape&) = default;
};

/** Prefer open shapes. Other triads use a movable E or A shape; slash chords and
    other qualities get a compact voicing with the bass on the lowest string. */
GuitarShape guitarShape (const Chord& chord);
} // namespace gc
