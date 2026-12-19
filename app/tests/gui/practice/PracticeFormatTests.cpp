// View logic of the practice view, mixer and transport (texts and the
// waveform drag rules of Views/PracticeView.swift and Views/MixerView.swift).
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "gc/gui/DisplayNames.h"
#include "gc/gui/practice/PracticeFormat.h"

using namespace gc;
using namespace gc::gui::practice;
using Catch::Matchers::WithinAbs;

namespace
{
SongAnalysis analysisAt (double bpm, double confidence)
{
    SongAnalysis analysis;
    analysis.detectedBPM = bpm;
    analysis.bpmConfidence = confidence;
    analysis.detectedKey = MusicalKey (9, true);
    analysis.keyConfidence = 0.8;
    return analysis;
}

LoopRegion loop (double start, double end) { return LoopRegion::make (start, end).value(); }
} // namespace

TEST_CASE ("Practice texts: speed, transpose, volume and rate", "[gui][practice]")
{
    CHECK (speedText (1.0f) == "100%");
    CHECK (speedText (0.75f) == "75%");
    CHECK (speedText (0.849999f) == "85%");
    CHECK (semitoneText (0) == "0");
    CHECK (semitoneText (3) == "+3");
    CHECK (semitoneText (-2) == "-2");
    CHECK (decibelsText (0) == juce::String::fromUTF8 ("−∞ dB"));
    CHECK (decibelsText (0.00005f) == juce::String::fromUTF8 ("−∞ dB"));
    CHECK (decibelsText (1) == "+0.0 dB");
    CHECK (decibelsText (2) == "+6.0 dB");
    CHECK (decibelsText (0.5f) == "-6.0 dB");
    CHECK (rateBadgeText (1) == juce::String::fromUTF8 ("1.00×"));
    CHECK (rateBadgeText (0.75f) == juce::String::fromUTF8 ("0.75×"));
    CHECK (loopRangeText (loop (5, 9.5)) == juce::String::fromUTF8 ("0:05 – 0:09"));
    CHECK (loopRangeText (loop (65, 130)) == juce::String::fromUTF8 ("1:05 – 2:10"));
}

TEST_CASE ("Practice texts: tempo, time signature and key", "[gui][practice]")
{
    auto sure = analysisAt (120, 0.9);
    CHECK (bpmText (sure, 1, 0) == "120 BPM");
    CHECK (bpmText (sure, 0.5f, 0) == "60 BPM");
    CHECK (originalBpmText (sure, 0) == "Original 120");

    auto unsure = analysisAt (120.4, 0.3);
    CHECK (bpmText (unsure, 1, 0) == juce::String::fromUTF8 ("≈120 BPM"));
    unsure.setFixedTempo (100);
    CHECK (bpmText (unsure, 1, 0) == "100 BPM");

    // No detected meter: 4/4 with no confidence.
    CHECK (meterText (sure) == juce::String::fromUTF8 ("≈4/4"));
    sure.detectedMeter = MeterEstimate { Meter::sixEight, 0, 1, 0.9 };
    CHECK (meterText (sure) == juce::String::fromUTF8 ("6/8 · 3+3"));
    sure.meterOverride = Meter::threeFour;
    CHECK (meterText (sure) == "3/4");

    CHECK (keyText (sure, 0) == "A minor");
    CHECK (keyText (sure, 2) == juce::String::fromUTF8 ("Am → Bm"));
    sure.detectedKey.reset();
    CHECK (keyText (sure, 0) == "Key unknown");
}

TEST_CASE ("Practice texts: quick mixes, the mix menu and chord labels", "[gui][practice]")
{
    CHECK (quickMixTitle (PracticePreset::originalMix) == "Full mix");
    CHECK (quickMixTitle (PracticePreset::guitarPractice) == "No guitar");
    CHECK (quickMixTitle (PracticePreset::guitarSolo) == "Guitar only");
    CHECK (quickMixTitle (PracticePreset::vocalsOnly) == gc::gui::displayName (PracticePreset::vocalsOnly));

    MixerState mixer ({ StemKind::vocals, StemKind::instrumental });
    CHECK (mixMenuTitle (mixer, {}) == gc::gui::displayName (PracticePreset::originalMix));

    mixer[StemKind::vocals].volume = 0.5f;
    auto saved = SavedMix::make ("Quiet vocals", mixer);
    // A preset match wins over a saved mix (only audibility counts for presets).
    CHECK (mixMenuTitle (mixer, { saved }) == gc::gui::displayName (PracticePreset::originalMix));
    mixer[StemKind::vocals].isMuted = true;
    mixer[StemKind::instrumental].isMuted = true;
    CHECK (mixMenuTitle (mixer, { saved }) == "Custom Mix");
    CHECK_FALSE (matchingMix (mixer, { saved }).has_value());
    saved = SavedMix::make ("Silence", mixer);
    CHECK (mixMenuTitle (mixer, { saved }) == "Silence");
    REQUIRE (matchingMix (mixer, { saved }).has_value());
    CHECK (matchingMix (mixer, { saved })->id == saved.id);

    ChordSegment segment { 0, 2, Chord (0, Chord::Quality::major), 0.9 };
    CHECK (chordLabel (segment, 0) == "C");
    CHECK (chordLabel (segment, 2) == "D");
    segment.confidence = 0.3;
    CHECK (chordLabel (segment, 0) == juce::String::fromUTF8 ("≈C"));
}

TEST_CASE ("Waveform positions are fractions of the width, clamped", "[gui][practice]")
{
    CHECK (fraction (50, 100) == 0.5);
    CHECK (fraction (-5, 100) == 0.0);
    CHECK (fraction (150, 100) == 1.0);
    CHECK (fraction (5, 0) == 0.0);
}

TEST_CASE ("A waveform drag spans a new loop in either direction", "[gui][practice]")
{
    // 100 points for 10 seconds: 10 points per second.
    auto forward = dragRegion (20, 50, 100, 10, std::nullopt);
    REQUIRE (forward.has_value());
    CHECK_THAT (forward->start(), WithinAbs (2, 1e-9));
    CHECK_THAT (forward->end(), WithinAbs (5, 1e-9));
    CHECK (dragRegion (50, 20, 100, 10, std::nullopt) == forward);
    // Shorter than LoopRegion::minimumDuration.
    CHECK_FALSE (dragRegion (20, 21, 100, 10, std::nullopt).has_value());
    // Nothing to loop in an empty view or song.
    CHECK_FALSE (dragRegion (20, 50, 0, 10, std::nullopt).has_value());
    CHECK_FALSE (dragRegion (20, 50, 100, 0, std::nullopt).has_value());
    // Positions outside the view clamp to the song.
    auto clamped = dragRegion (80, 140, 100, 10, std::nullopt);
    REQUIRE (clamped.has_value());
    CHECK_THAT (clamped->end(), WithinAbs (10, 1e-9));
}

TEST_CASE ("A waveform drag near a loop edge moves that edge (LoopRegion.moving)", "[gui][practice]")
{
    const auto current = loop (2, 5);
    // Starts 1 point from A: moves A.
    auto movedStart = dragRegion (21, 10, 100, 10, current);
    REQUIRE (movedStart.has_value());
    CHECK_THAT (movedStart->start(), WithinAbs (1, 1e-9));
    CHECK_THAT (movedStart->end(), WithinAbs (5, 1e-9));
    // Starts 1 point from B: moves B.
    auto movedEnd = dragRegion (49, 80, 100, 10, current);
    REQUIRE (movedEnd.has_value());
    CHECK_THAT (movedEnd->start(), WithinAbs (2, 1e-9));
    CHECK_THAT (movedEnd->end(), WithinAbs (8, 1e-9));
    // Exactly at the tolerance still grabs the edge.
    auto atTolerance = dragRegion (60, 70, 100, 10, current);
    REQUIRE (atTolerance.has_value());
    CHECK_THAT (atTolerance->start(), WithinAbs (2, 1e-9));
    CHECK_THAT (atTolerance->end(), WithinAbs (7, 1e-9));
    // Dragging A past B keeps the minimum length (moving clamps).
    auto pushed = dragRegion (20, 90, 100, 10, current);
    REQUIRE (pushed.has_value());
    CHECK_THAT (pushed->start(), WithinAbs (5 - LoopRegion::minimumDuration, 1e-9));
    // Far from both edges: a new loop.
    auto fresh = dragRegion (35, 90, 100, 10, current);
    REQUIRE (fresh.has_value());
    CHECK_THAT (fresh->start(), WithinAbs (3.5, 1e-9));
    CHECK_THAT (fresh->end(), WithinAbs (9, 1e-9));
}
