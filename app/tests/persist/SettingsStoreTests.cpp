#include <catch2/catch_test_macros.hpp>

#include "gc/persist/SettingsStore.h"

namespace
{
struct TempDirectory
{
    juce::File path = juce::File::getSpecialLocation (juce::File::tempDirectory)
                          .getNonexistentChildFile ("gc-settings-test", "", false);
    TempDirectory() { path.createDirectory(); }
    ~TempDirectory() { path.deleteRecursively(); }
};
} // namespace

TEST_CASE ("SettingsStore persists values in settings.json and reloads them", "[settings]")
{
    TempDirectory dir;
    const auto file = dir.path.getChildFile ("settings.json");
    {
        gc::persist::SettingsStore store (file);
        CHECK_FALSE (store.contains ("appLanguage"));
        CHECK_FALSE (store.getString ("appLanguage").has_value());
        CHECK_FALSE (file.exists());

        store.set ("appLanguage", "el");
        store.set ("tunerReference", 442.0);
        store.set ("rigSettings", nlohmann::json { { "drive", 0.5 }, { "monitoring", true } });
        CHECK (file.existsAsFile());
    }

    gc::persist::SettingsStore reloaded (file);
    CHECK (reloaded.getString ("appLanguage") == juce::String ("el"));
    CHECK (reloaded.getDouble ("tunerReference") == 442.0);
    REQUIRE (reloaded.get ("rigSettings").has_value());
    CHECK (reloaded.get ("rigSettings")->at ("monitoring") == true);

    // Type mismatches read as absent.
    CHECK_FALSE (reloaded.getDouble ("appLanguage").has_value());
    CHECK_FALSE (reloaded.getString ("tunerReference").has_value());

    reloaded.remove ("appLanguage");
    CHECK_FALSE (gc::persist::SettingsStore (file).contains ("appLanguage"));
    CHECK (gc::persist::SettingsStore (file).contains ("tunerReference"));

    // Same JSON shape as the Swift preferences: a plain object of keys.
    const auto onDisk = nlohmann::json::parse (file.loadFileAsString().toStdString());
    CHECK (onDisk.is_object());
    CHECK (onDisk.at ("tunerReference") == 442.0);
}

TEST_CASE ("SettingsStore keeps a damaged settings file aside and starts empty", "[settings]")
{
    TempDirectory dir;
    const auto file = dir.path.getChildFile ("settings.json");
    REQUIRE (file.replaceWithText ("{ not json"));

    gc::persist::SettingsStore store (file);
    CHECK_FALSE (store.contains ("appLanguage"));
    const auto backup = dir.path.getChildFile ("settings.invalid.json");
    CHECK (backup.loadFileAsString() == "{ not json");

    store.set ("appAppearance", "dark");
    CHECK (gc::persist::SettingsStore (file).getString ("appAppearance") == juce::String ("dark"));
    CHECK (backup.loadFileAsString() == "{ not json");
}

TEST_CASE ("SettingsStore treats a non-object document as empty", "[settings]")
{
    TempDirectory dir;
    const auto file = dir.path.getChildFile ("settings.json");
    REQUIRE (file.replaceWithText ("[1, 2]"));
    gc::persist::SettingsStore store (file);
    CHECK_FALSE (store.contains ("0"));
    CHECK (dir.path.getChildFile ("settings.invalid.json").existsAsFile());
}

TEST_CASE ("SettingsStore creates missing parent directories on write", "[settings]")
{
    TempDirectory dir;
    const auto file = dir.path.getChildFile ("nested").getChildFile ("settings.json");
    gc::persist::SettingsStore store (file);
    store.set ("appLanguage", "en");
    CHECK (file.existsAsFile());
}
