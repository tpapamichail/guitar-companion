#include "gc/gui/lyrics/LocalizedNumber.h"

#include "gc/support/Localization.h"

namespace gc::gui
{
juce::String localizedDecimal (double value, int decimals, const juce::String& languageCode)
{
    auto text = juce::String (value, juce::jmax (0, decimals));
    if (decimals <= 0)
        text = juce::String (juce::roundToInt (value));
    // Greek (like most of Europe) writes a decimal comma.
    if (gc::Localization::primaryLanguage (languageCode) == "el")
        text = text.replaceCharacter ('.', ',');
    return text;
}

juce::String localizedDecimal (double value, int decimals)
{
    return localizedDecimal (value, decimals, gc::Localization::shared().language());
}
} // namespace gc::gui
