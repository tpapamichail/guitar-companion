#pragma once

#include "gc/app/StudioController.h"
#include "gc/domain/Take.h"

#include <juce_core/juce_core.h>

/* Text shown by the guitar window and the takes list (the Swift views'
   String(format:) calls), kept apart so they can be tested. */
namespace gc::gui::StudioFormat
{
/** Monitoring latency: "7.5 ms". */
juce::String latency (double seconds);
/** Gain and tone controls: "+3 dB", "-12 dB". */
juce::String decibels (float value);
/** Mix and drive controls: "50%". */
juce::String percent (float fraction);
/** Delay time: "350 ms". */
juce::String milliseconds (double seconds);
/** Latency correction: "+10 ms", "-5 ms", "+0 ms". */
juce::String signedMilliseconds (double milliseconds);
/** Tuner deviation: "+3 ¢". */
juce::String cents (double cents);
/** Tuner frequency: "110.0 Hz". */
juce::String hertz (double frequency);
/** "<start>–<end> · <speed>% · <date>", e.g. "0:01–0:05 · 75% · 2026-12-19 10:30". */
juce::String takeDetails (const Take& take);
/** Plug-in menu entry: "<manufacturer> – <name>" (just the name without a manufacturer). */
juce::String pluginTitle (const app::StudioPlugin& plugin);
} // namespace gc::gui::StudioFormat
