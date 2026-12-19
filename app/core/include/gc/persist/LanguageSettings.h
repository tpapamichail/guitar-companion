#pragma once

#include "gc/persist/SettingsStore.h"
#include "gc/support/Localization.h"

#include <optional>
#include <string_view>

namespace gc::persist
{
/** App-only language override (port of LanguageSettings.swift).

    `automatic` (an absent `appLanguage` key) follows the system language:
    Greek when the system's primary language is Greek, otherwise English (the
    app ships only these two). Every change switches the Localization at once,
    so open windows relabel through its listeners. */
class LanguageSettings
{
public:
    enum class Language
    {
        automatic,
        greek,
        english
    };

    /** @param systemLanguage the OS UI language, e.g. juce::SystemStats::getDisplayLanguage(). */
    LanguageSettings (SettingsStore& store, Localization& localization, const juce::String& systemLanguage);

    Language selection() const { return current; }
    void setSelection (Language language);

    /** "el" or "en": the language in effect (the Swift `locale`). */
    juce::String languageCode() const;

    static std::string_view toString (Language language);
    static std::optional<Language> parse (std::string_view text);

private:
    void applyLanguage();

    SettingsStore& store;
    Localization& localization;
    Language automatic = Language::english;
    Language current = Language::automatic;
};
} // namespace gc::persist
