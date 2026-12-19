// Port of ChordAccuracyTests.swift: strummed guitar voicings (fretted notes
// with doubled roots and fifths, detuned, inverted, with melody and passing
// bass) through ChordEstimator.
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "AnalysisSignals.h"

#include "gc/analysis/ChordEstimator.h"
#include "gc/analysis/GuitarShape.h"
#include "gc/analysis/SongAnalysis.h"

#include <optional>
#include <string>
#include <vector>

using gc::Chord;
using gc::test::append;
using gc::test::strum;

namespace
{
constexpr double rate = gc::test::analysisRate;
using Names = std::vector<std::optional<std::string>>;

Names names (const std::vector<gc::ChordSegment>& segments)
{
    Names result;
    for (const auto& segment : segments)
        result.push_back (segment.chord ? std::optional (segment.chord->name()) : std::nullopt);
    return result;
}

std::vector<float> join (const std::vector<std::vector<int>>& shapes, double seconds)
{
    std::vector<float> audio;
    for (const auto& shape : shapes)
        append (audio, strum (shape, 440, seconds));
    return audio;
}

void checkShapes (const std::vector<Chord>& chords, double tuning, double seconds)
{
    const int openStrings[] = { 40, 45, 50, 55, 59, 64 };
    std::vector<float> audio;
    std::vector<double> beats;
    for (size_t c = 0; c < chords.size(); ++c)
    {
        const auto shape = gc::guitarShape (chords[c]);
        std::vector<int> fretted;
        for (size_t s = 0; s < 6; ++s)
            if (shape.frets[s])
                fretted.push_back (openStrings[s] + *shape.frets[s]);
        append (audio, strum (fretted, tuning, seconds));
        beats.push_back (static_cast<double> (c) * seconds);
    }
    const auto segments = gc::ChordEstimator::estimate (audio, rate, beats);
    std::vector<std::string> missed;
    for (size_t c = 0; c < chords.size(); ++c)
    {
        std::optional<Chord> actual;
        for (const auto& segment : segments)
            if (segment.start <= beats[c] && beats[c] < segment.end)
            {
                actual = segment.chord;
                break;
            }
        if (actual != chords[c])
            missed.push_back (chords[c].name() + " -> " + (actual ? actual->name() : "-"));
    }
    std::string list;
    for (const auto& miss : missed)
        list += miss + ", ";
    INFO ("Missed " << missed.size() << " of " << chords.size() << " at " << tuning << " Hz: " << list);
    CHECK (missed.empty());
}
} // namespace

TEST_CASE ("ChordAccuracy: recognises guitar shapes across tunings", "[analysis][chords][accuracy]")
{
    const double tuning = GENERATE (432.0, 440.0, 449.0);
    std::vector<Chord> chords;
    for (const auto& chord : Chord::all())
        if (chord.quality() == Chord::Quality::major || chord.quality() == Chord::Quality::minor)
            chords.push_back (chord);
    checkShapes (chords, tuning, 0.5);
}

TEST_CASE ("ChordAccuracy: extended shapes across all keys", "[analysis][chords][accuracy]")
{
    std::vector<Chord> chords;
    for (const auto& chord : Chord::all())
        if (chord.quality() != Chord::Quality::major && chord.quality() != Chord::Quality::minor)
            chords.push_back (chord);
    checkShapes (chords, 440, 1);
}

TEST_CASE ("ChordAccuracy: preserves a one-beat change between related chords", "[analysis][chords][accuracy]")
{
    const double beat = GENERATE (0.375, 0.5, 0.75);
    CAPTURE (beat);
    const auto c = strum ({ 48, 52, 55, 60, 64 }, 440, beat);
    const auto am = strum ({ 45, 52, 57, 60, 64 }, 440, beat);
    std::vector<float> audio;
    for (const auto* part : { &c, &c, &am, &c, &c })
        append (audio, *part);
    std::vector<double> beats;
    for (int i = 0; i < 5; ++i)
        beats.push_back (i * beat);
    const auto segments = gc::ChordEstimator::estimate (audio, rate, beats);
    CHECK (names (segments) == Names { "C", "Am", "C" });
    std::vector<double> starts;
    for (const auto& segment : segments)
        starts.push_back (segment.start);
    CHECK (starts == std::vector<double> { 0, 2 * beat, 3 * beat });
}

TEST_CASE ("ChordAccuracy: a single string with overtones is not a triad", "[analysis][chords][accuracy]")
{
    const int midi = GENERATE (40, 45, 50, 55, 59, 64);
    CAPTURE (midi);
    const auto segments = gc::ChordEstimator::estimate (strum ({ midi }, 440, 1), rate, std::nullopt);
    CHECK (! segments.empty());
    for (const auto& segment : segments)
        CHECK (! segment.chord.has_value());
}

TEST_CASE ("ChordAccuracy: broadband noise is not a triad", "[analysis][chords][accuracy]")
{
    const auto noise = gc::test::lcgNoise (123, static_cast<size_t> (rate * 2));
    const auto segments = gc::ChordEstimator::estimate (noise, rate, std::vector<double> { 0, 0.5, 1, 1.5 });
    CHECK (! segments.empty());
    for (const auto& segment : segments)
        CHECK (! segment.chord.has_value());
}

TEST_CASE ("ChordAccuracy: partial beats without frame centres do not invent rests", "[analysis][chords][accuracy]")
{
    const auto audio = strum ({ 48, 52, 55, 60, 64 }, 440, 1.15);
    for (double offset : { 0.03, 0.08 })
    {
        CAPTURE (offset);
        const auto segments = gc::ChordEstimator::estimate (audio, rate, std::vector<double> { offset, offset + 0.5, offset + 1 });
        CHECK (names (segments) == Names { "C" });
        REQUIRE (! segments.empty());
        CHECK (segments.front().start == 0);
        CHECK (segments.back().end == static_cast<double> (audio.size()) / rate);
    }
}

TEST_CASE ("ChordAccuracy: preserves a full beat of silence", "[analysis][chords][accuracy]")
{
    const auto c = strum ({ 48, 52, 55, 60, 64 });
    std::vector<float> audio = c;
    audio.resize (2 * c.size(), 0.0f);
    append (audio, c);
    const auto segments = gc::ChordEstimator::estimate (audio, rate, std::vector<double> { 0, 0.5, 1 });
    CHECK (names (segments) == Names { "C", std::nullopt, "C" });
}

TEST_CASE ("ChordAccuracy: recognises inversions with a bright melody", "[analysis][chords][accuracy]")
{
    // C/E, Am/E, F/A, G/B under a higher passing tone.
    const std::vector<std::vector<int>> shapes { { 40, 48, 55, 60, 64 }, { 40, 45, 52, 57, 60 }, { 45, 53, 60, 65 }, { 47, 55, 62, 67 } };
    const int melody[] = { 74, 71, 79, 76 };
    std::vector<float> audio;
    for (size_t i = 0; i < shapes.size(); ++i)
    {
        auto chord = strum (shapes[i], 440, 1);
        const auto note = strum ({ melody[i] }, 440, 0.25);
        for (size_t j = 0; j < note.size(); ++j)
            chord[j] += 1.5f * note[j];
        append (audio, chord);
    }
    const auto segments = gc::ChordEstimator::estimate (audio, rate, gc::test::strideTo (0.0, 4, 0.5));
    CHECK (names (segments) == Names { "C/E", "Am/E", "F/A", "G/B" });
}

TEST_CASE ("ChordAccuracy: sevenths and suspensions with and without beats", "[analysis][chords][accuracy]")
{
    const bool grid = GENERATE (true, false);
    CAPTURE (grid);
    const std::vector<std::vector<int>> shapes { { 48, 52, 55, 59 }, { 45, 52, 55, 60, 64 }, { 50, 57, 62, 64 }, { 50, 57, 62, 67 },
                                                 { 50, 57, 62, 66 }, { 43, 47, 50, 55, 59, 65 }, { 48, 52, 55, 60, 64 } };
    std::optional<std::vector<double>> beats;
    if (grid)
        beats = std::vector<double> { 0, 1, 2, 3, 4, 5, 6 };
    const auto segments = gc::ChordEstimator::estimate (join (shapes, 1), rate, beats);
    CHECK (names (segments) == Names { "Cmaj7", "Am7", "Dsus2", "Dsus4", "D", "G7", "C" });
}

TEST_CASE ("ChordAccuracy: clear extended chords can be confident", "[analysis][chords][accuracy]")
{
    const auto audio = join ({ { 48, 52, 55, 59 }, { 45, 48, 52, 55 }, { 50, 57, 64 }, { 50, 57, 67 } }, 1);
    const auto segments = gc::ChordEstimator::estimate (audio, rate, std::vector<double> { 0, 1, 2, 3 });
    CHECK (names (segments) == Names { "Cmaj7", "Am7", "Dsus2", "Dsus4" });
    for (const auto& segment : segments)
        CHECK (! gc::isUncertain (segment));
}

TEST_CASE ("ChordAccuracy: the bass can change under a held chord", "[analysis][chords][accuracy]")
{
    const bool grid = GENERATE (true, false);
    CAPTURE (grid);
    const auto audio = join ({ { 48, 55, 60, 64 }, { 40, 55, 60, 64 }, { 43, 55, 60, 64 }, { 38, 55, 60, 64 } }, 1);
    std::optional<std::vector<double>> beats;
    if (grid)
        beats = gc::test::strideTo (0.0, 4, 0.5);
    const auto segments = gc::ChordEstimator::estimate (audio, rate, beats);
    CHECK (names (segments) == Names { "C", "C/E", "C/G", "C/D" });
    for (size_t i = 0; i < segments.size(); ++i)
        CHECK (std::abs (segments[i].start - static_cast<double> (i)) <= (grid ? 0 : 0.15));
}

TEST_CASE ("ChordAccuracy: recognises sevenths with low bass inversions", "[analysis][chords][accuracy]")
{
    const auto audio = join ({ { 28, 48, 55, 59, 64 }, { 35, 43, 50, 53, 59 }, { 36, 45, 52, 55, 60 } }, 1);
    const auto segments = gc::ChordEstimator::estimate (audio, rate, std::vector<double> { 0, 1, 2 });
    CHECK (names (segments) == Names { "Cmaj7/E", "G7/B", "Am7/C" });
}

TEST_CASE ("ChordAccuracy: a short passing bass does not split the chord", "[analysis][chords][accuracy]")
{
    auto audio = strum ({ 48, 52, 55, 60, 64 }, 440, 1);
    const auto bass = strum ({ 40 }, 440, 0.12);
    for (size_t i = 0; i < bass.size(); ++i)
        audio[i + static_cast<size_t> (rate * 0.4)] += bass[i];
    const auto segments = gc::ChordEstimator::estimate (audio, rate, std::nullopt);
    CHECK (names (segments) == Names { "C" });
}

TEST_CASE ("ChordAccuracy: songs from the previous chord detector are reanalysed", "[analysis][chords][accuracy]")
{
    STATIC_CHECK (gc::SongAnalysis::currentVersion > 4);
}
