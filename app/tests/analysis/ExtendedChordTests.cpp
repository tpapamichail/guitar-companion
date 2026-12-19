// Port of the guide and shape parts of ExtendedChordTests.swift. The chord-symbol
// and codec parts are in MusicTheoryTests.cpp (WP1); the songbook line of
// `guideAndLyricsTransposeBothNotes` belongs to the lyrics work package.
#include <catch2/catch_test_macros.hpp>

#include "gc/analysis/ChordGuide.h"
#include "gc/analysis/GuitarShape.h"
#include "gc/analysis/SongAnalysis.h"

#include <algorithm>
#include <array>
#include <set>
#include <vector>

using gc::Chord;
using Q = gc::Chord::Quality;

TEST_CASE ("ExtendedChord: guide transposes both notes", "[analysis][chordguide]")
{
    const Chord chord (7, Q::dominantSeventh, 11);
    gc::SongAnalysis song;
    song.stemsFolder = "test";
    song.detectedBPM = 100;
    song.bpmConfidence = 1;
    song.chords = { gc::ChordSegment { 0, 2, chord, 1 } };
    CHECK (gc::chordGuide (song, 1, { .transpose = 2 }).current->chord.name() == "A7/C#");
}

TEST_CASE ("ExtendedChord: slash shapes keep the bass and defining tones", "[analysis][shape]")
{
    const std::array<int, 6> tuning { 40, 45, 50, 55, 59, 64 };
    for (const auto& chord : Chord::all())
    {
        for (int bass = 0; bass < 12; ++bass)
        {
            if (bass == chord.root())
                continue;
            const Chord slash (chord.root(), chord.quality(), bass);
            INFO (slash.name());
            const auto shape = gc::guitarShape (slash);
            std::vector<int> notes;
            for (size_t i = 0; i < 6; ++i)
                if (shape.frets[i])
                    notes.push_back (tuning[i] + *shape.frets[i]);
            REQUIRE (! notes.empty());
            CHECK (*std::min_element (notes.begin(), notes.end()) % 12 == bass);
            auto classes = chord.pitchClasses();
            std::set<int> required (classes.begin(), classes.end());
            required.insert (bass);
            if (required.size() == 5)
                required.erase ((chord.root() + 7) % 12);
            std::set<int> played;
            for (const auto note : notes)
                played.insert (note % 12);
            CHECK (played == required);
            std::vector<int> fingers;
            for (const auto& finger : shape.fingers)
                if (finger)
                    fingers.push_back (*finger);
            CHECK ((fingers.size() <= 4 && std::set<int> (fingers.begin(), fingers.end()).size() == fingers.size()));
            for (const auto& fret : shape.frets)
                if (fret)
                    CHECK ((*fret == 0 || (*fret >= shape.firstFret && *fret < shape.firstFret + 4)));
        }
    }
}
