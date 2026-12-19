#pragma once

#include <juce_core/juce_core.h>

namespace gc::gui
{
/** `value` with exactly `decimals` digits after the separator of the app
    language ("0,25" in Greek, "0.25" in English), like Swift's
    `String(format:locale:)` with the app locale. */
juce::String localizedDecimal (double value, int decimals, const juce::String& languageCode);

/** Same, with the language of gc::Localization::shared(). */
juce::String localizedDecimal (double value, int decimals);
} // namespace gc::gui
