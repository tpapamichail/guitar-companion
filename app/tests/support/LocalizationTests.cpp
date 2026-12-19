#include <catch2/catch_test_macros.hpp>

#include "gc/support/Localization.h"
#include "support/ScopedLanguage.h"

namespace
{
const char* const greekFile = "language: Greek\n"
                              "countries: gr cy\n"
                              "\n"
                              "// a comment\n"
                              "\"All Songs\" = \"Όλα τα τραγούδια\"\n"
                              "\"Mute {1}\" = \"Σίγαση: {1}\"\n"
                              "\"{1} h {2} min\" = \"{1} ώρ. {2} λεπ.\"\n"
                              "\"Import Audio…\" = \"Εισαγωγή ήχου…\"\n";

struct CountingListener final : gc::Localization::Listener
{
    int changes = 0;
    void languageChanged() override { ++changes; }
};
} // namespace

TEST_CASE ("Localization translates the active language and falls back to the English key", "[localization]")
{
    gc::Localization localization;
    localization.addTranslations ("el", juce::String::fromUTF8 (greekFile));

    CHECK (localization.language() == "en");
    CHECK (localization.translate ("All Songs") == "All Songs");

    localization.setLanguage ("el");
    CHECK (localization.language() == "el");
    CHECK (localization.translate ("All Songs") == juce::String::fromUTF8 ("Όλα τα τραγούδια"));
    CHECK (localization.translate (juce::String::fromUTF8 ("Import Audio…"))
           == juce::String::fromUTF8 ("Εισαγωγή ήχου…"));
    CHECK (localization.translate ("Not translated") == "Not translated");

    // A language without translations shows the English keys.
    localization.setLanguage ("fr");
    CHECK (localization.translate ("All Songs") == "All Songs");
}

TEST_CASE ("Localization tells listeners about real language changes only", "[localization]")
{
    gc::Localization localization;
    CountingListener listener;
    localization.addListener (&listener);

    localization.setLanguage ("el");
    CHECK (listener.changes == 1);
    localization.setLanguage ("el");
    CHECK (listener.changes == 1);
    localization.setLanguage ("en");
    CHECK (listener.changes == 2);

    localization.removeListener (&listener);
    localization.setLanguage ("el");
    CHECK (listener.changes == 2);
}

TEST_CASE ("Placeholders are positional and substituted once", "[localization]")
{
    using gc::substitute;
    CHECK (substitute ("Mute {1}", { "Bass" }) == "Mute Bass");
    CHECK (substitute ("{2} then {1}", { "a", "b" }) == "b then a");
    CHECK (substitute ("{1} and {1}", { "x" }) == "x and x");
    // Arguments are not substituted again, missing ones stay visible.
    CHECK (substitute ("{1} {2}", { "{2}" }) == "{2} {2}");
    CHECK (substitute ("{1}% of {3}", { "50" }) == "50% of {3}");
    CHECK (substitute ("{x} {} {12", { "a" }) == "{x} {} {12");
}

TEST_CASE ("gc::tr uses the shared localization and formats arguments", "[localization]")
{
    auto& shared = gc::Localization::shared();
    // Replaces the shared Greek table: the guard restores the bundled one.
    const gc::test::ScopedLanguage restore ("en");
    shared.addTranslations ("el", juce::String::fromUTF8 (greekFile));

    shared.setLanguage ("el");
    CHECK (gc::tr ("All Songs") == juce::String::fromUTF8 ("Όλα τα τραγούδια"));
    CHECK (gc::tr ("Import Audio…") == juce::String::fromUTF8 ("Εισαγωγή ήχου…"));
    CHECK (gc::tr ("Mute {1}", juce::String ("Bass")) == juce::String::fromUTF8 ("Σίγαση: Bass"));
    CHECK (gc::tr ("{1} h {2} min", 2, 15) == juce::String::fromUTF8 ("2 ώρ. 15 λεπ."));
    CHECK (gc::tr ("Mute {1}", "Μπάσο") == juce::String::fromUTF8 ("Σίγαση: Μπάσο"));

    shared.setLanguage ("en");
    CHECK (gc::tr ("{1} h {2} min", 2, 15) == "2 h 15 min");
    CHECK (gc::tr ("Mute {1}", std::string ("Drums")) == "Mute Drums");
}

TEST_CASE ("Language codes are reduced to the primary language", "[localization]")
{
    CHECK (gc::Localization::primaryLanguage ("el-GR") == "el");
    CHECK (gc::Localization::primaryLanguage ("el_GR") == "el");
    CHECK (gc::Localization::primaryLanguage ("EN") == "en");
    CHECK (gc::Localization::primaryLanguage ("") == "");
}
