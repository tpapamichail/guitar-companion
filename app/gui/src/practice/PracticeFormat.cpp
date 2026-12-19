#include "gc/gui/practice/PracticeFormat.h"

#include "gc/gui/DisplayNames.h"
#include "gc/library/TimeFormatting.h"
#include "gc/support/Localization.h"

#include <cmath>
#include <cstdio>

namespace gc::gui::practice
{
namespace
{
juce::String utf8 (const std::string& text) { return juce::String::fromUTF8 (text.data(), static_cast<int> (text.size())); }

juce::String approx() { return juce::String::fromUTF8 ("≈"); }

/** Swift String(format: "%.0f"). */
juce::String wholeNumber (double value)
{
    char text[32];
    std::snprintf (text, sizeof (text), "%.0f", value);
    return text;
}
} // namespace

juce::String speedText (float rate) { return juce::String (static_cast<int> (std::round (rate * 100.0f))) + "%"; }

juce::String semitoneText (float semitones)
{
    const auto st = static_cast<int> (semitones);
    return st == 0 ? juce::String ("0") : (st > 0 ? "+" : "") + juce::String (st);
}

juce::String decibelsText (float volume)
{
    if (volume <= 0.0001f)
        return juce::String::fromUTF8 ("−∞ dB");
    // Swift String(format: "%+.1f dB").
    char text[32];
    std::snprintf (text, sizeof (text), "%+.1f dB", 20.0 * std::log10 (static_cast<double> (volume)));
    return text;
}

juce::String rateBadgeText (float rate) { return juce::String (static_cast<double> (rate), 2) + juce::String::fromUTF8 ("×"); }

juce::String loopRangeText (const LoopRegion& loop)
{
    return utf8 (TimeFormatting::clock (loop.start())) + juce::String::fromUTF8 (" – ") + utf8 (TimeFormatting::clock (loop.end()));
}

juce::String bpmText (const SongAnalysis& analysis, float rate, double time)
{
    const auto uncertain = ! analysis.bpmOverride.has_value() && analysis.bpmConfidence < 0.5;
    return (uncertain ? approx() : juce::String()) + wholeNumber (analysis.practiceBPM (rate, time)) + " BPM";
}

juce::String originalBpmText (const SongAnalysis& analysis, double time)
{
    return gc::tr ("Original {1}", wholeNumber (analysis.practiceBPM (1.0f, time)));
}

juce::String meterText (const SongAnalysis& analysis)
{
    const auto uncertain = ! analysis.meterOverride.has_value() && analysis.meterConfidence() < 0.5;
    return (uncertain ? approx() : juce::String()) + utf8 (meterLabel (analysis.meter()));
}

juce::String keyText (const SongAnalysis& analysis, int transposition)
{
    const auto key = analysis.key();
    if (! key)
        return gc::tr ("Key unknown");
    if (transposition == 0)
        return utf8 (key->name());
    return utf8 (key->shortName()) + juce::String::fromUTF8 (" → ") + utf8 (key->transposed (transposition).shortName());
}

juce::String quickMixTitle (PracticePreset preset)
{
    switch (preset)
    {
        case PracticePreset::originalMix: return gc::tr ("Full mix");
        case PracticePreset::guitarPractice: return gc::tr ("No guitar");
        case PracticePreset::guitarSolo: return gc::tr ("Guitar only");
        case PracticePreset::vocalsOnly:
        case PracticePreset::rhythmSection:
        case PracticePreset::withoutVocals: return displayName (preset);
    }
    return displayName (preset);
}

std::optional<SavedMix> matchingMix (const MixerState& mixer, const std::vector<SavedMix>& mixes)
{
    for (const auto& mix : mixes)
        if (mixer.applying (mix) == mixer)
            return mix;
    return std::nullopt;
}

juce::String mixMenuTitle (const MixerState& mixer, const std::vector<SavedMix>& mixes)
{
    if (const auto preset = matchingPreset (mixer))
        return displayName (*preset);
    if (const auto saved = matchingMix (mixer, mixes))
        return utf8 (saved->name);
    return gc::tr ("Custom Mix");
}

juce::String chordLabel (const ChordSegment& segment, int transposition)
{
    if (! segment.chord)
        return {};
    return (isUncertain (segment) ? approx() : juce::String()) + utf8 (segment.chord->transposed (transposition).name());
}

double fraction (double x, double width) { return width > 0 ? juce::jlimit (0.0, 1.0, x / width) : 0.0; }

std::optional<LoopRegion> dragRegion (double startX, double currentX, double width, double duration,
                                      const std::optional<LoopRegion>& loop)
{
    if (! (width > 0) || ! (duration > 0))
        return std::nullopt;
    const auto a = fraction (startX, width) * duration;
    const auto b = fraction (currentX, width) * duration;
    if (loop)
    {
        const auto left = std::abs (a - loop->start());
        const auto right = std::abs (a - loop->end());
        if (std::min (left, right) * width / duration <= handleTolerance)
            return loop->moving (left <= right ? LoopRegion::Edge::start : LoopRegion::Edge::end, b, duration);
    }
    return LoopRegion::make (std::min (a, b), std::max (a, b));
}
} // namespace gc::gui::practice
