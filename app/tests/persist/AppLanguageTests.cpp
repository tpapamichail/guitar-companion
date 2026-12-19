// Port of AppLanguageTests.swift `selectionChangesStringsImmediatelyAndSurvivesRelaunch`.
// The Greek chord-name tests of that file live in analysis/MusicTheoryTests.cpp (WP1).
#include <catch2/catch_test_macros.hpp>

#include "gc/persist/LanguageSettings.h"

namespace
{
using Language = gc::persist::LanguageSettings::Language;

struct TempSettingsFile
{
    juce::File directory = juce::File::getSpecialLocation (juce::File::tempDirectory)
                               .getNonexistentChildFile ("gc-language-test", "", false);
    juce::File file = directory.getChildFile ("settings.json");
    ~TempSettingsFile() { directory.deleteRecursively(); }
};

juce::String greekTranslations()
{
    return juce::File (GC_RESOURCES_DIR).getChildFile ("i18n/el.txt").loadFileAsString();
}

juce::String utf8 (const char* text) { return juce::String::fromUTF8 (text); }
} // namespace

TEST_CASE ("Selection changes strings immediately and survives relaunch", "[settings][language]")
{
    TempSettingsFile temp;
    gc::persist::SettingsStore defaults (temp.file);
    gc::Localization strings;
    strings.addTranslations ("el", greekTranslations());

    // The system language decides "automatic"; use one that differs from both
    // choices' effect on the test so restoring it is observable.
    gc::persist::LanguageSettings settings (defaults, strings, "en-GB");
    CHECK (settings.selection() == Language::automatic);
    const auto systemLanguage = settings.languageCode();
    CHECK (systemLanguage == "en");

    settings.setSelection (Language::greek);
    CHECK (settings.languageCode() == "el");
    CHECK (strings.translate ("All Songs") == utf8 ("Όλα τα τραγούδια"));

    gc::persist::SettingsStore relaunchedDefaults (temp.file);
    gc::persist::LanguageSettings restored (relaunchedDefaults, strings, "en-GB");
    CHECK (restored.selection() == Language::greek);
    restored.setSelection (Language::english);
    CHECK (restored.languageCode() == "en");
    CHECK (strings.translate ("All Songs") == "All Songs");
    restored.setSelection (Language::automatic);
    CHECK (restored.languageCode() == systemLanguage);

    gc::persist::SettingsStore finalDefaults (temp.file);
    CHECK (gc::persist::LanguageSettings (finalDefaults, strings, "en-GB").selection() == Language::automatic);
    CHECK_FALSE (finalDefaults.contains ("appLanguage"));
}

TEST_CASE ("Automatic language follows a Greek system language", "[settings][language]")
{
    TempSettingsFile temp;
    gc::persist::SettingsStore defaults (temp.file);
    gc::Localization strings;
    strings.addTranslations ("el", greekTranslations());

    gc::persist::LanguageSettings settings (defaults, strings, "el-GR");
    CHECK (settings.selection() == Language::automatic);
    CHECK (settings.languageCode() == "el");
    CHECK (strings.language() == "el");
    CHECK (strings.translate ("All Songs") == utf8 ("Όλα τα τραγούδια"));

    // Any other system language falls back to English, like the Swift bundle.
    gc::persist::LanguageSettings french (defaults, strings, "fr-FR");
    CHECK (french.languageCode() == "en");
    CHECK (strings.translate ("All Songs") == "All Songs");
}

TEST_CASE ("Language settings store the Swift raw values and ignore unknown ones", "[settings][language]")
{
    TempSettingsFile temp;
    gc::persist::SettingsStore defaults (temp.file);
    gc::Localization strings;

    defaults.set ("appLanguage", "de");
    gc::persist::LanguageSettings settings (defaults, strings, "en");
    CHECK (settings.selection() == Language::automatic);

    settings.setSelection (Language::greek);
    CHECK (defaults.getString ("appLanguage") == juce::String ("el"));
    settings.setSelection (Language::english);
    CHECK (defaults.getString ("appLanguage") == juce::String ("en"));
}

TEST_CASE ("The converted Greek file uses neutral wording instead of Mac", "[settings][language]")
{
    gc::Localization strings;
    strings.addTranslations ("el", greekTranslations());
    strings.setLanguage ("el");

    CHECK_FALSE (greekTranslations().contains ("Mac"));
    CHECK (strings.translate ("Search sends the title and artist to LRCLIB. Audio stays on this computer.")
           == utf8 ("Η αναζήτηση στέλνει τίτλο και καλλιτέχνη στο LRCLIB. Ο ήχος μένει σε αυτόν τον υπολογιστή."));
    // Placeholders were converted to positional arguments in key and value.
    CHECK (gc::substitute (strings.translate ("{1} h {2} min"), { "1", "5" }) == utf8 ("1 ώρ. 5 λεπ."));
    CHECK (gc::substitute (strings.translate ("At Practice Speed and Pitch ({1}%, {2})"), { "75", "+2" })
           == utf8 ("Με την ταχύτητα και τον τόνο εξάσκησης (75%, +2)"));
}
