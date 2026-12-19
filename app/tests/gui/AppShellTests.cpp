// App shell pieces of WP12: display names, debug flags, bundled translations,
// settings window and relabelling on a language change.
#include "library/GuiTestSupport.h"

#include <catch2/catch_test_macros.hpp>

#include "gc/gui/DebugFlags.h"
#include "gc/gui/DisplayNames.h"
#include "gc/gui/GuitarCompanionApplication.h"
#include "gc/gui/library/RootComponent.h"
#include "gc/gui/SettingsWindow.h"
#include "gc/gui/Theme.h"

namespace
{
juce::String utf8 (const char* text) { return juce::String::fromUTF8 (text); }

/** Switches the shared Localization for one test and restores it. */
struct SharedLanguage
{
    juce::String previous = gc::Localization::shared().language();
    explicit SharedLanguage (const juce::String& code)
    {
        gc::gui::loadBundledTranslations (gc::Localization::shared());
        gc::Localization::shared().setLanguage (code);
    }
    ~SharedLanguage() { gc::Localization::shared().setLanguage (previous); }
};

struct TempDirectory
{
    juce::File path = juce::File::getSpecialLocation (juce::File::tempDirectory)
                          .getNonexistentChildFile ("gc-shell-test", "", false);
    TempDirectory() { path.createDirectory(); }
    ~TempDirectory() { path.deleteRecursively(); }
};

template <typename T>
T* findChild (juce::Component& parent, const juce::String& componentID)
{
    if (auto* found = dynamic_cast<T*> (parent.findChildWithID (componentID)))
        return found;
    for (auto* child : parent.getChildren())
        if (auto* found = findChild<T> (*child, componentID))
            return found;
    return nullptr;
}
} // namespace

TEST_CASE ("The bundled Greek translations are embedded in the app", "[gui][shell]")
{
    gc::Localization strings;
    gc::gui::loadBundledTranslations (strings);
    CHECK (strings.hasTranslations ("el"));
    strings.setLanguage ("el");
    CHECK (strings.translate ("All Songs") == utf8 ("Όλα τα τραγούδια"));
}

TEST_CASE ("Display names are translated", "[gui][shell]")
{
    using namespace gc;
    CHECK (gui::displayName (StemKind::vocals) == "Vocals");
    CHECK (gui::displayName (SeparationMode::band4) == "Standard band (4 stems)");
    CHECK (gui::displayName (QualityTier::max) == "Maximum quality");
    CHECK (gui::displayName (PracticePreset::guitarPractice) == "Guitar Practice (No Guitar)");

    SharedLanguage greek ("el");
    CHECK (gui::displayName (StemKind::vocals) == utf8 ("Φωνή"));
    CHECK (gui::displayName (StemKind::other) == utf8 ("Άλλα"));
    CHECK (gui::displayName (SeparationMode::vocals) == utf8 ("Φωνή / Ορχηστρικό"));
    CHECK (gui::displayName (QualityTier::studio) == utf8 ("Ποιότητα στούντιο"));
    CHECK (gui::displayName (PracticePreset::withoutVocals) == utf8 ("Χωρίς φωνή"));
    for (auto stem : allStemKinds)
        CHECK (gui::displayName (stem).isNotEmpty());
    for (auto preset : allPracticePresets)
        CHECK (gui::displayName (preset).isNotEmpty());
}

TEST_CASE ("Debug flags accept the Swift and the portable spellings", "[gui][shell]")
{
    const auto cwd = juce::File::getSpecialLocation (juce::File::tempDirectory);
    const auto absolute = cwd.getChildFile ("lib").getFullPathName();

    const auto swift = gc::gui::DebugFlags::parse ({ "-GCDebugRoot", absolute, "-GCDebugImport", "song.wav",
                                                     "-GCDebugSnapshotDir", "shots", "-GCDebugMode", "band6",
                                                     "-GCDebugQuality", "max", "-appLanguage", "el" },
                                                   cwd);
    REQUIRE (swift.root.has_value());
    CHECK (swift.root->getFullPathName() == absolute);
    CHECK (swift.importAudio == cwd.getChildFile ("song.wav"));
    CHECK (swift.snapshotDir == cwd.getChildFile ("shots"));
    CHECK (swift.mode == juce::String ("band6"));
    CHECK (swift.quality == juce::String ("max"));
    CHECK (swift.language == juce::String ("el"));
    CHECK (swift.isActive());

    const auto portable = gc::gui::DebugFlags::parse ({ "--gc-debug-root", absolute, "--gc-debug-shortcut-test=fix.wav",
                                                        "--gc-debug-lyrics", "a.lrc", "--app-language=en" },
                                                      cwd);
    CHECK (portable.root == juce::File (absolute));
    CHECK (portable.shortcutTest == cwd.getChildFile ("fix.wav"));
    CHECK (portable.lyrics == cwd.getChildFile ("a.lrc"));
    CHECK (portable.language == juce::String ("en"));

    const auto none = gc::gui::DebugFlags::parse ({ "-NSDocumentRevisionsDebugMode", "YES", "-GCDebugRoot" }, cwd);
    CHECK_FALSE (none.root.has_value());
    CHECK_FALSE (none.isActive());
}

TEST_CASE ("The settings window changes language and appearance at once", "[gui][shell]")
{
    TempDirectory temp;
    gc::persist::SettingsStore store (temp.path.getChildFile ("settings.json"));
    gc::Localization strings;
    gc::gui::loadBundledTranslations (strings);
    gc::persist::LanguageSettings language (store, strings, "en");
    std::vector<gc::gui::AppearanceMode> applied;
    gc::persist::AppearanceSettings appearance (store, [&] (auto mode) { applied.push_back (mode); });

    gc::gui::SettingsComponent settings (language, appearance, strings);
    auto* languageBox = findChild<juce::ComboBox> (settings, "language");
    auto* dark = findChild<juce::Button> (settings, "appearance.dark");
    auto* title = findChild<juce::Label> (settings, "languageLabel");
    REQUIRE (languageBox != nullptr);
    REQUIRE (dark != nullptr);
    REQUIRE (title != nullptr);
    CHECK (title->getText() == "App language");
    CHECK (languageBox->getNumItems() == 3);
    CHECK (languageBox->getSelectedItemIndex() == 0);

    languageBox->setSelectedItemIndex (1, juce::sendNotificationSync); // Ελληνικά
    CHECK (language.selection() == gc::persist::LanguageSettings::Language::greek);
    CHECK (store.getString ("appLanguage") == juce::String ("el"));
    CHECK (title->getText() == utf8 ("Γλώσσα εφαρμογής"));
    CHECK (languageBox->getItemText (0) == utf8 ("Αυτόματα (γλώσσα συστήματος)"));
    CHECK (languageBox->getSelectedItemIndex() == 1);

    REQUIRE (dark->onClick != nullptr);
    dark->onClick();
    CHECK (appearance.selection() == gc::gui::AppearanceMode::dark);
    CHECK (applied.back() == gc::gui::AppearanceMode::dark);
    CHECK (dark->getToggleState());
}

TEST_CASE ("The main window content relabels when the language changes", "[gui][shell]")
{
    gc::test::AppFixture fixture;
    gc::test::FakeDialogs dialogs;
    gc::gui::RootComponent main (fixture.app(), dialogs);
    auto* allSongs = findChild<juce::Button> (main, "sidebar.allSongs");
    auto* import = findChild<juce::Button> (main, "import");
    REQUIRE (allSongs != nullptr);
    REQUIRE (import != nullptr);
    {
        SharedLanguage english ("en");
        CHECK (allSongs->getButtonText() == "All Songs");
        CHECK (import->getButtonText() == utf8 ("Import Audio…"));
    }
    {
        SharedLanguage greek ("el");
        CHECK (allSongs->getButtonText() == utf8 ("Όλα τα τραγούδια"));
        CHECK (import->getButtonText() == utf8 ("Εισαγωγή ήχου…"));
    }
}
