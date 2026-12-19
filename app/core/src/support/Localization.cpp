#include "gc/support/Localization.h"

namespace gc
{
Localization::Localization() = default;
Localization::~Localization() = default;

Localization& Localization::shared()
{
    static Localization instance;
    return instance;
}

void Localization::addTranslations (const juce::String& languageCode, const juce::String& fileContents)
{
    translations[primaryLanguage (languageCode)] =
        std::make_unique<juce::LocalisedStrings> (fileContents, false);
}

bool Localization::hasTranslations (const juce::String& languageCode) const
{
    return translations.count (primaryLanguage (languageCode)) > 0;
}

void Localization::setLanguage (const juce::String& languageCode)
{
    const auto code = primaryLanguage (languageCode);
    if (code == activeLanguage)
        return;
    activeLanguage = code;
    listeners.call ([] (Listener& listener) { listener.languageChanged(); });
}

juce::String Localization::translate (const juce::String& key) const
{
    const auto found = translations.find (activeLanguage);
    if (found == translations.end())
        return key;
    return found->second->translate (key);
}

void Localization::addListener (Listener* listener) { listeners.add (listener); }
void Localization::removeListener (Listener* listener) { listeners.remove (listener); }

juce::String Localization::primaryLanguage (const juce::String& languageCode)
{
    return languageCode.upToFirstOccurrenceOf ("-", false, false)
        .upToFirstOccurrenceOf ("_", false, false)
        .trim()
        .toLowerCase();
}

juce::String substitute (const juce::String& text, std::initializer_list<juce::String> arguments)
{
    const auto* args = arguments.begin();
    const auto count = static_cast<int> (arguments.size());
    juce::String result;
    result.preallocateBytes (text.getNumBytesAsUTF8() + 16);

    int start = 0;
    while (start < text.length())
    {
        const auto open = text.indexOfChar (start, '{');
        if (open < 0)
            break;
        const auto close = text.indexOfChar (open + 1, '}');
        if (close < 0)
            break;
        const auto digits = text.substring (open + 1, close);
        const auto index = digits.containsOnly ("0123456789") && digits.isNotEmpty() ? digits.getIntValue() : 0;
        result += text.substring (start, open);
        if (index >= 1 && index <= count)
            result += args[index - 1];
        else
            result += text.substring (open, close + 1);
        start = close + 1;
    }
    result += text.substring (start);
    return result;
}
} // namespace gc
