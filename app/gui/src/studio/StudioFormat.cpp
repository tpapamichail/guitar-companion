#include "gc/gui/studio/StudioFormat.h"

#include "gc/library/TimeFormatting.h"

#include <cmath>
#include <cstdio>

namespace gc::gui::StudioFormat
{
namespace
{
/** printf formatting of one number (the Swift views use String(format:)). */
juce::String format (const char* pattern, double value)
{
    char buffer[64];
    std::snprintf (buffer, sizeof (buffer), pattern, value);
    return juce::String::fromUTF8 (buffer);
}
} // namespace

juce::String latency (double seconds) { return format ("%.1f ms", seconds * 1000); }
juce::String decibels (float value) { return format ("%+.0f dB", static_cast<double> (value)); }
juce::String percent (float fraction) { return format ("%.0f%%", static_cast<double> (fraction) * 100); }
juce::String milliseconds (double seconds) { return format ("%.0f ms", seconds * 1000); }
juce::String signedMilliseconds (double milliseconds) { return format ("%+.0f ms", milliseconds); }
juce::String cents (double value) { return format ("%+.0f \xc2\xa2", value); }
juce::String hertz (double frequency) { return format ("%.1f Hz", frequency); }

juce::String takeDetails (const Take& take)
{
    const auto when = juce::Time (static_cast<juce::int64> (std::llround (take.date.unixSeconds() * 1000)));
    return juce::String (TimeFormatting::clock (take.start)) + juce::String::fromUTF8 ("\xe2\x80\x93")
           + juce::String (TimeFormatting::clock (take.end)) + juce::String::fromUTF8 (" \xc2\xb7 ")
           + juce::String (std::lround (take.rate * 100)) + juce::String::fromUTF8 ("% \xc2\xb7 ")
           + when.formatted ("%Y-%m-%d %H:%M");
}

juce::String pluginTitle (const app::StudioPlugin& plugin)
{
    if (plugin.manufacturer.empty())
        return juce::String::fromUTF8 (plugin.name.c_str());
    return juce::String::fromUTF8 ((plugin.manufacturer + " \xe2\x80\x93 " + plugin.name).c_str());
}
} // namespace gc::gui::StudioFormat
