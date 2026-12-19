#include "gc/analysis/GuitarShape.h"

#include <algorithm>
#include <climits>
#include <numeric>
#include <vector>

namespace gc
{
namespace
{
using Strings = std::array<std::optional<int>, 6>;
constexpr std::nullopt_t x = std::nullopt;

GuitarShape shape (Strings frets, Strings fingers, int firstFret = 1,
                   std::optional<GuitarShape::StringRange> barre = std::nullopt)
{
    return { frets, fingers, firstFret, barre };
}

/** Find a compact voicing with one string per note. The bass goes first.
    For five distinct pitches, leave out the fifth to keep four fingers. */
GuitarShape compactShape (const Chord& chord)
{
    static constexpr std::array<int, 6> tuning { 40, 45, 50, 55, 59, 64 };
    const int root = chord.root();
    const int low = chord.bass().value_or (root);
    std::vector<int> upper;
    for (const int pitch : chord.pitchClasses())
        if (pitch != low)
            upper.push_back (pitch);
    if (upper.size() == 4)
        std::erase (upper, (root + 7) % 12);

    Strings frets {};
    Strings best {};
    int bestCost = INT_MAX;

    const auto search = [&] (const auto& self, int start, const std::vector<int>& notes, int minFret, int maxFret,
                             int gaps) -> void {
        if (notes.empty())
        {
            const int stretch = std::max (0, maxFret - minFret);
            const int cost = maxFret + 2 * stretch + 3 * gaps;
            if (cost < bestCost)
            {
                bestCost = cost;
                best = frets;
            }
            return;
        }
        const int lastString = 6 - static_cast<int> (notes.size());
        for (int string = start; string <= lastString; ++string)
        {
            const auto s = static_cast<size_t> (string);
            for (const int note : notes)
            {
                if (! (start > 0 || note == low))
                    continue;
                const int first = (note - tuning[s] % 12 + 12) % 12;
                for (int fret = first; fret <= 17; fret += 12)
                {
                    const int lo = fret == 0 ? minFret : std::min (minFret, fret);
                    const int hi = std::max (maxFret, fret);
                    if (! (hi - lo <= 3 && hi < bestCost))
                        continue;
                    // Open strings above a high fretted bass can sound lower.
                    if (start > 0 && fret == 0)
                    {
                        const auto bassString = std::find_if (frets.begin(), frets.end(),
                                                              [] (const std::optional<int>& f) { return f.has_value(); });
                        if (bassString != frets.end())
                        {
                            const auto b = static_cast<size_t> (bassString - frets.begin());
                            if (tuning[s] <= tuning[b] + **bassString)
                                continue;
                        }
                    }
                    frets[s] = fret;
                    std::vector<int> rest;
                    for (const int other : notes)
                        if (other != note)
                            rest.push_back (other);
                    self (self, string + 1, rest, lo, hi, gaps + (start == 0 ? 0 : string - start));
                    frets[s] = std::nullopt;
                }
            }
        }
    };
    std::vector<int> notes { low };
    notes.insert (notes.end(), upper.begin(), upper.end());
    search (search, 0, notes, 18, 0, 0);

    // Every supported combination has a solution in the first 17 frets.
    std::vector<size_t> pressed;
    for (size_t i = 0; i < best.size(); ++i)
        if (best[i].value_or (0) > 0)
            pressed.push_back (i);
    std::stable_sort (pressed.begin(), pressed.end(), [&best] (size_t a, size_t b) { return *best[a] < *best[b]; });
    Strings fingers {};
    for (size_t index = 0; index < pressed.size(); ++index)
        fingers[pressed[index]] = static_cast<int> (index) + 1;
    int highest = 0;
    for (const auto& fret : best)
        if (fret)
            highest = std::max (highest, *fret);
    const int firstFret = highest <= 4 ? 1 : *best[pressed.front()];
    return shape (best, fingers, firstFret);
}
} // namespace

GuitarShape guitarShape (const Chord& chord)
{
    using Q = Chord::Quality;
    if (chord.bass())
        return compactShape (chord);
    const int root = chord.root();
    const auto quality = chord.quality();
    if (root == 7 && quality == Q::dominantSeventh)
        return shape ({ 3, 2, 0, 0, 0, 1 }, { 3, 2, x, x, x, 1 });
    if (root == 0 && quality == Q::majorSeventh)
        return shape ({ x, 3, 2, 0, 0, 0 }, { x, 3, 2, x, x, x });
    if (root == 9 && quality == Q::minorSeventh)
        return shape ({ x, 0, 2, 0, 1, 0 }, { x, x, 2, x, 1, x });
    if (root == 2 && quality == Q::sus2)
        return shape ({ x, x, 0, 2, 3, 0 }, { x, x, x, 1, 3, x });
    if (root == 2 && quality == Q::sus4)
        return shape ({ x, x, 0, 2, 3, 3 }, { x, x, x, 1, 3, 4 });
    if (quality != Q::major && quality != Q::minor)
        return compactShape (chord);

    const bool minor = chord.isMinor();
    if (root == 0 && ! minor)
        return shape ({ x, 3, 2, 0, 1, 0 }, { x, 3, 2, x, 1, x });
    if (root == 2 && ! minor)
        return shape ({ x, x, 0, 2, 3, 2 }, { x, x, x, 1, 3, 2 });
    if (root == 2 && minor)
        return shape ({ x, x, 0, 2, 3, 1 }, { x, x, x, 2, 3, 1 });
    if (root == 4 && ! minor)
        return shape ({ 0, 2, 2, 1, 0, 0 }, { x, 2, 3, 1, x, x });
    if (root == 4 && minor)
        return shape ({ 0, 2, 2, 0, 0, 0 }, { x, 2, 3, x, x, x });
    if (root == 7 && ! minor)
        return shape ({ 3, 2, 0, 0, 0, 3 }, { 2, 1, x, x, x, 3 });
    if (root == 9 && ! minor)
        return shape ({ x, 0, 2, 2, 2, 0 }, { x, x, 1, 2, 3, x });
    if (root == 9 && minor)
        return shape ({ x, 0, 2, 2, 1, 0 }, { x, x, 2, 3, 1, x });
    if (root >= 5 && root <= 8)
    {
        // Movable E shape.
        const int f = root - 4;
        return shape ({ f, f + 2, f + 2, minor ? f : f + 1, f, f }, { 1, 3, 4, minor ? 1 : 2, 1, 1 }, f,
                      GuitarShape::StringRange { 0, 5 });
    }
    // Movable A shape.
    const int f = (root + 3) % 12;
    return shape ({ x, f, f + 2, f + 2, minor ? f + 1 : f + 2, f },
                  { x, 1, minor ? 3 : 2, minor ? 4 : 3, minor ? 2 : 4, 1 }, f, GuitarShape::StringRange { 1, 5 });
}
} // namespace gc
