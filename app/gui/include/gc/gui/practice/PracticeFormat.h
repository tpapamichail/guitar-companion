#pragma once

#include "gc/analysis/SongAnalysis.h"
#include "gc/domain/LoopRegion.h"
#include "gc/domain/MixerState.h"
#include "gc/domain/PracticeData.h"
#include "gc/domain/PracticePreset.h"

#include <juce_core/juce_core.h>

#include <optional>
#include <vector>

/* View logic of the practice view, mixer and transport bar that needs no
   component: texts shown next to the controls and the waveform drag rules
   (Views/PracticeView.swift, Views/MixerView.swift). */
namespace gc::gui::practice
{
/** "100%" (rounded, like `Int((rate * 100).rounded())`). */
juce::String speedText (float rate);
/** "0", "+3", "-2" (Swift `%+d` of the truncated value). */
juce::String semitoneText (float semitones);
/** "−∞ dB" at silence, otherwise "%+.1f dB" of 20·log10(volume). */
juce::String decibelsText (float volume);
/** The transport's "1.00×". */
juce::String rateBadgeText (float rate);
/** "0:05 – 0:09". */
juce::String loopRangeText (const LoopRegion& loop);
/** Practice tempo at `time`, "≈" when detected with low confidence: "≈120 BPM". */
juce::String bpmText (const SongAnalysis& analysis, float rate, double time);
/** "Original 120" under the tempo when the speed is not 1. */
juce::String originalBpmText (const SongAnalysis& analysis, double time);
/** The time signature button, "≈" when automatic with low confidence. */
juce::String meterText (const SongAnalysis& analysis);
/** The key menu's title: the key, "A → B" while transposed, or "Key unknown". */
juce::String keyText (const SongAnalysis& analysis, int transposition);
/** Short preset names of the quick-mix buttons ("Full mix", "No guitar", "Guitar only"). */
juce::String quickMixTitle (PracticePreset preset);
/** The mix menu's title: the matching preset, saved mix, or "Custom Mix". */
juce::String mixMenuTitle (const MixerState& mixer, const std::vector<SavedMix>& mixes);
/** The saved mix the mixer currently equals, if any. */
std::optional<SavedMix> matchingMix (const MixerState& mixer, const std::vector<SavedMix>& mixes);
/** A chord segment's label: "≈" marks low confidence; transposed by the practice pitch. */
juce::String chordLabel (const ChordSegment& segment, int transposition);

/** Fraction of `width` at `x`, clamped to 0…1 (0 when the width is empty). */
double fraction (double x, double width);

/** Pointer travel below which a waveform gesture is a click (seek), not a drag. */
inline constexpr double clickTolerance = 3;
/** Distance in points within which a drag starting near a loop edge moves that edge. */
inline constexpr double handleTolerance = 10;

/** The loop a waveform drag from `startX` to `currentX` describes: it moves the
    nearer edge of `loop` when it started within `handleTolerance` of it,
    otherwise it spans the dragged range. nullopt when too short or the view is empty. */
std::optional<LoopRegion> dragRegion (double startX, double currentX, double width, double duration,
                                      const std::optional<LoopRegion>& loop);
} // namespace gc::gui::practice
