#include "gc/persist/LanguageSettings.h"

namespace gc::persist
{
namespace
{
constexpr auto key = "appLanguage";
}

LanguageSettings::LanguageSettings (SettingsStore& settingsStore,
                                    Localization& strings,
                                    const juce::String& systemLanguage)
    : store (settingsStore), localization (strings)
{
    automatic = Localization::primaryLanguage (systemLanguage) == "el" ? Language::greek : Language::english;
    if (const auto stored = store.getString (key))
    {
        const auto parsed = parse (stored->toStdString());
        if (parsed && *parsed != Language::automatic)
            current = *parsed;
    }
    applyLanguage();
}

void LanguageSettings::setSelection (Language language)
{
    current = language;
    if (language == Language::automatic)
        store.remove (key);
    else
        store.set (key, std::string (toString (language)));
    applyLanguage();
}

juce::String LanguageSettings::languageCode() const
{
    const auto effective = current == Language::automatic ? automatic : current;
    return juce::String (std::string (toString (effective)));
}

void LanguageSettings::applyLanguage() { localization.setLanguage (languageCode()); }

std::string_view LanguageSettings::toString (Language language)
{
    switch (language)
    {
        case Language::automatic: return "automatic";
        case Language::greek: return "el";
        case Language::english: return "en";
    }
    return "automatic";
}

std::optional<LanguageSettings::Language> LanguageSettings::parse (std::string_view text)
{
    for (auto language : { Language::automatic, Language::greek, Language::english })
        if (toString (language) == text)
            return language;
    return std::nullopt;
}
} // namespace gc::persist
