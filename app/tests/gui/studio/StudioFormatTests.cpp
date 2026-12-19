// The guitar window's and the takes list's number formatting (Swift String(format:)).
#include <catch2/catch_test_macros.hpp>

#include "gc/gui/studio/StudioFormat.h"

namespace F = gc::gui::StudioFormat;

TEST_CASE ("StudioFormat: rig values read like the Swift guitar panel", "[gui][studio][format]")
{
    CHECK (F::latency (0.0075) == "7.5 ms");
    CHECK (F::latency (0.01234) == "12.3 ms");
    CHECK (F::decibels (3.4f) == "+3 dB");
    CHECK (F::decibels (-12.0f) == "-12 dB");
    CHECK (F::decibels (0.0f) == "+0 dB");
    CHECK (F::percent (0.5f) == "50%");
    CHECK (F::percent (0.0f) == "0%");
    CHECK (F::percent (1.0f) == "100%");
    CHECK (F::milliseconds (0.35) == "350 ms");
    CHECK (F::signedMilliseconds (10) == "+10 ms");
    CHECK (F::signedMilliseconds (-5) == "-5 ms");
    CHECK (F::signedMilliseconds (0) == "+0 ms");
}

TEST_CASE ("StudioFormat: tuner readings", "[gui][studio][format]")
{
    CHECK (F::cents (3.4) == juce::String::fromUTF8 ("+3 \xc2\xa2"));
    CHECK (F::cents (-12.6) == juce::String::fromUTF8 ("-13 \xc2\xa2"));
    CHECK (F::hertz (110) == "110.0 Hz");
    CHECK (F::hertz (82.4069) == "82.4 Hz");
}

TEST_CASE ("StudioFormat: takes and plug-ins", "[gui][studio][format]")
{
    gc::Take take;
    take.start = 1.5;
    take.end = 65;
    take.rate = 0.75;
    const auto local = juce::Time (2026, 11, 19, 10, 30); // 19 Dec 2026, local time
    take.date = gc::Date::fromUnix (static_cast<double> (local.toMilliseconds()) / 1000.0);
    CHECK (F::takeDetails (take) == juce::String::fromUTF8 ("0:01\xe2\x80\x93" "1:05 \xc2\xb7 75% \xc2\xb7 2026-12-19 10:30"));

    CHECK (F::pluginTitle ({ { "VST3", "id" }, "Gain", "Acme" }) == juce::String::fromUTF8 ("Acme \xe2\x80\x93 Gain"));
    CHECK (F::pluginTitle ({ { "VST3", "id" }, "Gain", "" }) == "Gain");
}
