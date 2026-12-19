// Port of ChordGuideTests.swift.
#include <catch2/catch_test_macros.hpp>

#include "gc/analysis/ChordGuide.h"
#include "gc/analysis/GuitarShape.h"
#include "gc/analysis/SongAnalysis.h"

#include <algorithm>
#include <array>
#include <set>
#include <vector>

using gc::Chord;
using gc::ChordSegment;
using gc::GuitarShape;
using gc::LoopRegion;
using gc::SongAnalysis;

namespace
{
const Chord d (2, false);
const Chord am (9, true);

SongAnalysis song (std::vector<ChordSegment> segments)
{
    SongAnalysis a;
    a.stemsFolder = "job";
    a.detectedBPM = 120;
    a.bpmConfidence = 1;
    a.chords = std::move (segments);
    return a;
}

ChordSegment part (double start, double end, std::optional<Chord> chord)
{
    return { start, end, chord, chord == am ? 0.3 : 1 };
}

LoopRegion loop (double start, double end) { return *LoopRegion::make (start, end); }

using Frets = std::array<std::optional<int>, 6>;
constexpr std::nullopt_t x = std::nullopt;
} // namespace

TEST_CASE ("ChordGuide: shapes play every chord tone in standard tuning", "[analysis][chordguide][shape]")
{
    const std::array<int, 6> tuning { 4, 9, 2, 7, 11, 4 };
    for (const auto& chord : Chord::all())
    {
        INFO (chord.name());
        const auto shape = gc::guitarShape (chord);
        std::vector<int> notes;
        for (size_t i = 0; i < tuning.size(); ++i)
        {
            if (const auto fret = shape.frets[i])
            {
                notes.push_back ((tuning[i] + *fret) % 12);
                if (*fret > 0)
                {
                    CHECK ((*fret >= shape.firstFret && *fret < shape.firstFret + 4));
                    const auto finger = shape.fingers[i].value_or (0);
                    CHECK ((finger >= 1 && finger <= 4));
                    continue;
                }
                CHECK (*fret == 0);
            }
            CHECK (shape.fingers[i] == std::nullopt);
        }
        REQUIRE (! notes.empty());
        CHECK (notes.front() == chord.root());
        const auto classes = chord.pitchClasses();
        CHECK (std::set<int> (notes.begin(), notes.end()) == std::set<int> (classes.begin(), classes.end()));
        for (int finger = 1; finger <= 4; ++finger)
        {
            std::vector<int> positions;
            for (int i = 0; i < 6; ++i)
                if (shape.fingers[static_cast<size_t> (i)] == finger)
                    positions.push_back (i);
            if (positions.size() > 1)
            {
                CHECK (shape.barre == GuitarShape::StringRange { positions.front(), positions.back() });
                for (const auto i : positions)
                    CHECK (shape.frets[static_cast<size_t> (i)] == shape.firstFret);
            }
        }
    }
}

TEST_CASE ("ChordGuide: open and barre fingerings read from low E to high E", "[analysis][chordguide][shape]")
{
    CHECK (gc::guitarShape (am).frets == Frets { x, 0, 2, 2, 1, 0 });
    CHECK (gc::guitarShape (am).fingers == Frets { x, x, 2, 3, 1, x });
    CHECK (gc::guitarShape (am).barre == std::nullopt);
    CHECK (gc::guitarShape (d).frets == Frets { x, x, 0, 2, 3, 2 });
    CHECK (gc::guitarShape (d).fingers == Frets { x, x, x, 1, 3, 2 });
    const auto cm = gc::guitarShape (am.transposed (3));
    CHECK (cm.firstFret == 3);
    CHECK (cm.barre == GuitarShape::StringRange { 1, 5 });
    CHECK (cm.frets == Frets { x, 3, 5, 5, 4, 3 });
}

TEST_CASE ("ChordGuide: approach follows song time and seconds follow playback rate", "[analysis][chordguide]")
{
    auto a = song ({ part (0, 5, d), part (5, 7, am) });
    CHECK (gc::chordGuide (a, 1).progress == 0);
    const auto cue = gc::chordGuide (a, 4.5, { .rate = 0.5f, .transpose = 3 });
    CHECK (cue.current->chord.name() == "F");
    CHECK (cue.next->chord.name() == "Cm");
    CHECK (cue.next->isUncertain);
    CHECK (cue.progress == 0.75);
    CHECK (cue.secondsRemaining == 1);
    CHECK (gc::chordGuide (a, 4.999).progress > 0.999);
    const auto hit = gc::chordGuide (a, 5);
    CHECK ((hit.isOnset && hit.current->chord == am));
    CHECK ((hit.next == std::nullopt && hit.secondsRemaining == std::nullopt));
    CHECK (! gc::chordGuide (a, 5.3).isOnset);
    a.bpmOverride = 60;
    CHECK (gc::chordGuide (a, 4.5).progress == 0.875);
}

TEST_CASE ("ChordGuide: silence and re-entry are not treated as a held chord", "[analysis][chordguide]")
{
    const auto a = song ({ part (0, 1, d), part (1, 2, d), part (2, 3, std::nullopt), part (3, 4, d) });
    CHECK (gc::chordGuide (a, 0.5).secondsRemaining == 2.5);
    CHECK (! gc::chordGuide (a, 1).isOnset);
    CHECK (gc::chordGuide (a, 2.5).current == std::nullopt);
    CHECK (gc::chordGuide (a, 2.5).next->chord == d);
    CHECK (gc::chordGuide (a, 3).isOnset);
    CHECK (gc::chordGuide (a, 4).next == std::nullopt);
    CHECK (gc::chordGuide (song ({}), 0).current == std::nullopt);
}

TEST_CASE ("ChordGuide: loop targets the audible entry including partial chords and rests", "[analysis][chordguide]")
{
    const auto a = song ({ part (0, 2, d), part (2, 4, am), part (4, 6, d) });
    const auto l = loop (1, 3.5);
    const auto cue = gc::chordGuide (a, 3, { .loop = l });
    CHECK ((cue.next->chord == d && cue.secondsRemaining == 0.5));
    CHECK (gc::chordGuide (a, 1.01, { .loop = l }).isOnset);
    const auto same = gc::chordGuide (a, 3.5, { .loop = LoopRegion::make (2.5, 4) });
    CHECK ((same.next == std::nullopt && same.secondsRemaining == std::nullopt));
    const auto rest = song ({ part (0, 2, std::nullopt), part (2, 3, am), part (3, 4, d) });
    const auto wrapped = gc::chordGuide (rest, 3.25, { .loop = l });
    CHECK ((wrapped.next->chord == am && wrapped.secondsRemaining == 1.25));
    const auto held = loop (1, 5);
    CHECK (gc::chordGuide (a, 4.5, { .loop = held }).secondsRemaining == 1.5);
    CHECK (! gc::chordGuide (a, 1, { .loop = held }).isOnset);
}

TEST_CASE ("ChordGuide: count-in targets the first audible chord even after seeking", "[analysis][chordguide]")
{
    const auto a = song ({ part (0, 2, std::nullopt), part (2, 5, am), part (5, 9, d) });
    const auto cue = gc::chordGuide (a, 3, { .rate = 0.5f, .leadIn = 1 });
    CHECK ((cue.current == std::nullopt && cue.next->chord == am));
    CHECK ((cue.secondsRemaining == 2 && cue.progress == 0.5));
    CHECK (! cue.isOnset);
    CHECK (cue.isCountingIn);
    CHECK (gc::chordGuide (a, 1, { .leadIn = 0.5 }).secondsRemaining == 1.5);
}

TEST_CASE ("ChordGuide: a just-started chord is an onset", "[analysis][chordguide]")
{
    const auto a = song ({ part (0, 5, d) });
    CHECK (! gc::chordGuide (a, 2).isOnset);
    CHECK (gc::chordGuide (a, 2, { .justStarted = true }).isOnset);
}
