// Port of Tests/GuitarCompanionCoreTests/AppearanceSettingsTests.swift.
#include <catch2/catch_test_macros.hpp>

#include "gc/persist/AppearanceSettings.h"

#include <vector>

namespace
{
using Mode = gc::persist::AppearanceSettings::Mode;

struct TempSettingsFile
{
    juce::File directory = juce::File::getSpecialLocation (juce::File::tempDirectory)
                               .getNonexistentChildFile ("gc-appearance-test", "", false);
    juce::File file = directory.getChildFile ("settings.json");
    ~TempSettingsFile() { directory.deleteRecursively(); }
};
} // namespace

TEST_CASE ("AppearanceSettings applies at launch and on change and remembers each choice", "[settings][appearance]")
{
    TempSettingsFile temp;
    gc::persist::SettingsStore defaults (temp.file);

    std::vector<Mode> applied;
    gc::persist::AppearanceSettings settings (defaults, [&] (Mode mode) { applied.push_back (mode); });
    CHECK (applied == std::vector<Mode> { Mode::system });

    for (auto mode : { Mode::dark, Mode::light, Mode::system })
    {
        applied.clear();
        settings.setSelection (mode);
        CHECK (applied == std::vector<Mode> { mode });

        applied.clear();
        gc::persist::SettingsStore relaunched (temp.file);
        gc::persist::AppearanceSettings restored (relaunched, [&] (Mode m) { applied.push_back (m); });
        CHECK (restored.selection() == mode);
        CHECK (applied == std::vector<Mode> { mode });
    }
    CHECK_FALSE (gc::persist::SettingsStore (temp.file).contains ("appAppearance"));
}

TEST_CASE ("AppearanceSettings stores the Swift raw values", "[settings][appearance]")
{
    TempSettingsFile temp;
    gc::persist::SettingsStore defaults (temp.file);
    gc::persist::AppearanceSettings settings (defaults, [] (Mode) {});
    settings.setSelection (Mode::dark);
    CHECK (defaults.getString ("appAppearance") == juce::String ("dark"));
    settings.setSelection (Mode::light);
    CHECK (defaults.getString ("appAppearance") == juce::String ("light"));
}

TEST_CASE ("Unknown appearance value follows the system without changing the language", "[settings][appearance]")
{
    TempSettingsFile temp;
    gc::persist::SettingsStore defaults (temp.file);
    defaults.set ("appAppearance", "unknown");
    defaults.set ("appLanguage", "el");

    gc::persist::AppearanceSettings settings (defaults, [] (Mode) {});
    CHECK (settings.selection() == Mode::system);
    settings.setSelection (Mode::light);
    CHECK (defaults.getString ("appLanguage") == juce::String ("el"));
}
