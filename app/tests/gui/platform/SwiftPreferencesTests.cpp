// WP18: one-time import of the Swift app's UserDefaults into settings.json,
// reading fixture plists (XML and binary) the way the app reads the real one.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "gc/gui/platform/SwiftPreferences.h"
#include "gc/persist/SettingsStore.h"
#include "gc/studio/RigSettings.h"
#include "gc/support/Warnings.h"

#include <limits>

#if JUCE_MAC
 #include <CoreFoundation/CoreFoundation.h>
#endif

GC_BEGIN_EXACT_FLOAT_COMPARE
using gc::gui::platform::SwiftPreferences;
using Catch::Matchers::WithinAbs;

namespace
{
juce::File fixture (const char* name)
{
    return juce::File (GC_TEST_FIXTURES_DIR).getChildFile ("swift-preferences").getChildFile (name);
}

struct TempSettings
{
    juce::File directory = juce::File::getSpecialLocation (juce::File::tempDirectory)
                               .getChildFile ("gc-swift-import-" + juce::Uuid().toString());
    TempSettings() { directory.createDirectory(); }
    ~TempSettings() { directory.deleteRecursively(); }
    juce::File file() const { return directory.getChildFile ("settings.json"); }
};

constexpr std::uint32_t fourCC (const char (&code)[5])
{
    return (std::uint32_t (std::uint8_t (code[0])) << 24) | (std::uint32_t (std::uint8_t (code[1])) << 16)
           | (std::uint32_t (std::uint8_t (code[2])) << 8) | std::uint32_t (std::uint8_t (code[3]));
}

const gc::AudioUnitTriple appleDelay { fourCC ("aufx"), fourCC ("dely"), fourCC ("appl") };

SwiftPreferences fullPreferences()
{
    SwiftPreferences p;
    p.appLanguage = "el";
    p.appAppearance = "dark";
    p.tunerReference = 442;
    p.rigSettings = R"({"inputGainDB":3,"drive":0.45,"monitoring":false,"bufferFrames":64,)"
                    R"("plugin":{"type":1635083896,"subtype":1684368505,"manufacturer":1634758764}})";
    return p;
}
} // namespace

#if JUCE_MAC
TEST_CASE ("Swift preferences are read from an XML plist", "[platform][swift-import]")
{
    const auto prefs = gc::gui::platform::readSwiftPreferences (fixture ("full.plist"));
    REQUIRE (prefs.has_value());
    CHECK (prefs->appLanguage == "el");
    CHECK (prefs->appAppearance == "dark");
    REQUIRE (prefs->tunerReference.has_value());
    CHECK_THAT (*prefs->tunerReference, WithinAbs (442, 1e-9));
    REQUIRE (prefs->rigSettings.has_value());
    const auto rig = gc::decodeRigSettings (nlohmann::json::parse (*prefs->rigSettings));
    CHECK (rig.inputDeviceUID == "AppleUSBAudioEngine:Focusrite:Scarlett Solo:1:1");
    CHECK (rig.plugin == appleDelay);
}

TEST_CASE ("Swift preferences are read from a binary plist without changing it", "[platform][swift-import]")
{
    const auto file = fixture ("full-binary.plist");
    juce::MemoryBlock before;
    REQUIRE (file.loadFileAsData (before));
    const auto modified = file.getLastModificationTime();

    const auto prefs = gc::gui::platform::readSwiftPreferences (file);
    REQUIRE (prefs.has_value());
    CHECK (prefs->appLanguage == "el");
    CHECK (prefs->appAppearance == "dark");
    CHECK (prefs->tunerReference == 442.0);
    CHECK (prefs->rigSettings.has_value());

    juce::MemoryBlock after;
    REQUIRE (file.loadFileAsData (after));
    CHECK (after == before);
    CHECK (file.getLastModificationTime() == modified);
}

TEST_CASE ("Swift preference values of the wrong type are left out", "[platform][swift-import]")
{
    const auto prefs = gc::gui::platform::readSwiftPreferences (fixture ("invalid-values.plist"));
    REQUIRE (prefs.has_value());
    CHECK (prefs->appLanguage == "fr"); // a string: the import validates the value
    CHECK_FALSE (prefs->appAppearance.has_value()); // integer
    CHECK_FALSE (prefs->tunerReference.has_value()); // string
    CHECK (prefs->rigSettings == "not json"); // data
}

TEST_CASE ("A missing or damaged Swift plist reads as nothing", "[platform][swift-import]")
{
    CHECK_FALSE (gc::gui::platform::readSwiftPreferences (fixture ("missing.plist")).has_value());
    CHECK_FALSE (gc::gui::platform::readSwiftPreferences (fixture ("not-a-plist.plist")).has_value());
}

TEST_CASE ("An unknown preferences domain reads as nothing", "[platform][swift-import]")
{
    CHECK_FALSE (gc::gui::platform::readSwiftPreferencesDomain ("app.guitarcompanion.tests.missing-" + juce::Uuid().toString())
                     .has_value());
}

TEST_CASE ("Swift preferences are read from a live preferences domain", "[platform][swift-import]")
{
    // A throwaway domain written through CFPreferences, like UserDefaults does.
    const auto domain = "app.guitarcompanion.tests.import-" + juce::Uuid().toString();
    const auto cf = [] (const juce::String& text) { return text.toCFString(); };
    const auto app = cf (domain);
    const auto language = cf ("appLanguage"), tuner = cf ("tunerReference"), rig = cf ("rigSettings");
    const double reference = 436;
    const auto number = CFNumberCreate (kCFAllocatorDefault, kCFNumberDoubleType, &reference);
    const std::string json = R"({"drive":0.5})";
    const auto data = CFDataCreate (kCFAllocatorDefault, reinterpret_cast<const UInt8*> (json.data()),
                                    static_cast<CFIndex> (json.size()));
    const auto el = cf ("el");
    CFPreferencesSetAppValue (language, el, app);
    CFPreferencesSetAppValue (tuner, number, app);
    CFPreferencesSetAppValue (rig, data, app);
    CFPreferencesAppSynchronize (app);

    const auto prefs = gc::gui::platform::readSwiftPreferencesDomain (domain);

    for (auto key : { language, tuner, rig })
        CFPreferencesSetAppValue (key, nullptr, app);
    CFPreferencesAppSynchronize (app);
    juce::File::getSpecialLocation (juce::File::userHomeDirectory)
        .getChildFile ("Library/Preferences/" + domain + ".plist")
        .deleteFile();
    for (CFTypeRef ref : { (CFTypeRef) app, (CFTypeRef) language, (CFTypeRef) tuner, (CFTypeRef) rig,
                           (CFTypeRef) number, (CFTypeRef) data, (CFTypeRef) el })
        CFRelease (ref);

    REQUIRE (prefs.has_value());
    CHECK (prefs->appLanguage == "el");
    CHECK_FALSE (prefs->appAppearance.has_value());
    CHECK (prefs->tunerReference == 436.0);
    CHECK (prefs->rigSettings == json);
}

TEST_CASE ("The fixture plist imports into settings.json", "[platform][swift-import]")
{
    TempSettings temp;
    gc::persist::SettingsStore store (temp.file());
    const auto result = gc::gui::platform::importSwiftPreferences (
        store, gc::gui::platform::readSwiftPreferences (fixture ("full-binary.plist")));

    CHECK (result.performed);
    CHECK (result.legacyPlugin == appleDelay);
    gc::persist::SettingsStore reopened (temp.file());
    CHECK (reopened.getString ("appLanguage") == juce::String ("el"));
    CHECK (reopened.getString ("appAppearance") == juce::String ("dark"));
    CHECK (reopened.getDouble ("tunerReference") == 442.0);
    const auto rig = gc::decodeRigSettings (*reopened.get ("rigSettings"));
    CHECK (rig.inputGainDB == 3.0f);
    CHECK (rig.outputVolume == 0.7f);
    CHECK_FALSE (rig.monitoring);
    CHECK (rig.latencyNudgeMS == 4.5);
    CHECK (rig.inputChannel == 1);
    CHECK (rig.bufferFrames == 64);
    CHECK (rig.plugin == appleDelay);
    CHECK_FALSE (rig.pluginID.has_value());
}
#else
TEST_CASE ("Swift preferences exist only on macOS", "[platform][swift-import]")
{
    CHECK_FALSE (gc::gui::platform::readSwiftPreferences (fixture ("full.plist")).has_value());
    CHECK_FALSE (gc::gui::platform::readSwiftPreferencesDomain().has_value());
}
#endif

TEST_CASE ("The Swift import writes every valid value once", "[platform][swift-import]")
{
    TempSettings temp;
    gc::persist::SettingsStore store (temp.file());

    const auto result = gc::gui::platform::importSwiftPreferences (store, fullPreferences());

    CHECK (result.performed);
    CHECK (result.importedKeys
           == std::vector<std::string> { "appLanguage", "appAppearance", "tunerReference", "rigSettings" });
    CHECK (store.getString ("appLanguage") == juce::String ("el"));
    CHECK (store.getString ("appAppearance") == juce::String ("dark"));
    CHECK (store.getDouble ("tunerReference") == 442.0);
    REQUIRE (store.get ("rigSettings").has_value());
    CHECK (store.get ("rigSettings")->is_object()); // the JUCE shape, not a string of JSON
    const auto rig = gc::decodeRigSettings (*store.get ("rigSettings"));
    CHECK (rig.inputGainDB == 3.0f);
    CHECK (rig.drive == 0.45f);
    CHECK_FALSE (rig.monitoring);
    CHECK (rig.bufferFrames == 64);
    CHECK (rig.plugin == appleDelay);
    CHECK (result.legacyPlugin == appleDelay);
    CHECK (store.get (gc::gui::platform::swiftImportMarkerKey) == nlohmann::json (true));
}

TEST_CASE ("The Swift import runs only once", "[platform][swift-import]")
{
    TempSettings temp;
    {
        gc::persist::SettingsStore store (temp.file());
        CHECK (gc::gui::platform::importSwiftPreferences (store, std::nullopt).performed);
        CHECK (store.get (gc::gui::platform::swiftImportMarkerKey) == nlohmann::json (true));
    }
    gc::persist::SettingsStore store (temp.file());
    const auto again = gc::gui::platform::importSwiftPreferences (store, fullPreferences());
    CHECK_FALSE (again.performed);
    CHECK (again.importedKeys.empty());
    CHECK_FALSE (again.legacyPlugin.has_value());
    CHECK_FALSE (store.contains ("appLanguage"));
    CHECK_FALSE (store.contains ("rigSettings"));
}

TEST_CASE ("The Swift import keeps values the JUCE settings already hold", "[platform][swift-import]")
{
    TempSettings temp;
    gc::persist::SettingsStore store (temp.file());
    store.set ("appLanguage", "en");
    store.set ("tunerReference", 438.0);

    const auto result = gc::gui::platform::importSwiftPreferences (store, fullPreferences());

    CHECK (result.importedKeys == std::vector<std::string> { "appAppearance", "rigSettings" });
    CHECK (store.getString ("appLanguage") == juce::String ("en"));
    CHECK (store.getDouble ("tunerReference") == 438.0);
    CHECK (store.getString ("appAppearance") == juce::String ("dark"));
}

TEST_CASE ("The Swift import skips invalid values", "[platform][swift-import]")
{
    TempSettings temp;
    gc::persist::SettingsStore store (temp.file());
    SwiftPreferences p;
    p.appLanguage = "fr";
    p.appAppearance = "sepia";
    p.tunerReference = std::numeric_limits<double>::quiet_NaN();
    p.rigSettings = "not json";

    const auto result = gc::gui::platform::importSwiftPreferences (store, p);

    CHECK (result.performed);
    CHECK (result.importedKeys.empty());
    CHECK_FALSE (store.contains ("appLanguage"));
    CHECK_FALSE (store.contains ("appAppearance"));
    CHECK_FALSE (store.contains ("tunerReference"));
    CHECK_FALSE (store.contains ("rigSettings"));
    CHECK (store.contains (gc::gui::platform::swiftImportMarkerKey));

    SECTION ("rig settings with a wrongly typed value")
    {
        TempSettings other;
        gc::persist::SettingsStore second (other.file());
        SwiftPreferences q;
        q.rigSettings = R"({"drive":"loud"})";
        CHECK (gc::gui::platform::importSwiftPreferences (second, q).importedKeys.empty());
        CHECK_FALSE (second.contains ("rigSettings"));
    }
}

TEST_CASE ("The Swift tuner reference is limited to the tuner's range", "[platform][swift-import]")
{
    TempSettings temp;
    gc::persist::SettingsStore store (temp.file());
    SwiftPreferences p;
    p.tunerReference = 470;
    gc::gui::platform::importSwiftPreferences (store, p);
    CHECK (store.getDouble ("tunerReference") == 450.0);
}

TEST_CASE ("Rig settings that already name a JUCE plug-in need no legacy lookup", "[platform][swift-import]")
{
    TempSettings temp;
    gc::persist::SettingsStore store (temp.file());
    SwiftPreferences p;
    p.rigSettings = R"({"plugin":{"type":1635083896,"subtype":1684368505,"manufacturer":1634758764},)"
                    R"("pluginID":{"format":"AudioUnit","identifier":"AudioUnit-AUDelay-1-2"}})";
    const auto result = gc::gui::platform::importSwiftPreferences (store, p);
    CHECK (result.importedKeys == std::vector<std::string> { "rigSettings" });
    CHECK_FALSE (result.legacyPlugin.has_value());
}

TEST_CASE ("An Audio Unit triple maps to JUCE's identifier", "[platform][swift-import]")
{
    CHECK (gc::gui::platform::audioUnitIdentifier (appleDelay) == "AudioUnit:Effects/aufx,dely,appl");
    CHECK (gc::gui::platform::audioUnitIdentifier ({ fourCC ("aumf"), fourCC ("abcd"), fourCC ("Manu") })
           == "AudioUnit:Effects/aumf,abcd,Manu");
    CHECK (gc::gui::platform::audioUnitIdentifier ({ fourCC ("aumu"), fourCC ("synt"), fourCC ("Manu") })
           == "AudioUnit:Synths/aumu,synt,Manu");
    CHECK (gc::gui::platform::audioUnitIdentifier ({ fourCC ("aufc"), fourCC ("vari"), fourCC ("appl") })
           == "AudioUnit:aufc,vari,appl");
}

TEST_CASE ("The legacy Audio Unit resolves from the catalog, scanning it when unknown", "[platform][swift-import]")
{
    const gc::PluginReference delay { "AudioUnit", "AudioUnit-AUDelay-3a9f-61756678" };
    juce::StringArray scanned;
    bool known = false;
    const auto find = [&] (const gc::AudioUnitTriple& triple) -> std::optional<gc::PluginReference> {
        if (known && triple == appleDelay)
            return delay;
        return std::nullopt;
    };
    const auto scan = [&] (const juce::String& identifier) {
        scanned.add (identifier);
        known = true;
    };

    SECTION ("already in the catalog: no scan")
    {
        known = true;
        CHECK (gc::gui::platform::resolveLegacyPlugin (appleDelay, find, scan) == delay);
        CHECK (scanned.isEmpty());
    }
    SECTION ("unknown: scans that one Audio Unit")
    {
        CHECK (gc::gui::platform::resolveLegacyPlugin (appleDelay, find, scan) == delay);
        CHECK (scanned == juce::StringArray { "AudioUnit:Effects/aufx,dely,appl" });
    }
    SECTION ("not installed")
    {
        const auto missing = [&] (const juce::String& identifier) { scanned.add (identifier); };
        CHECK_FALSE (gc::gui::platform::resolveLegacyPlugin (appleDelay, find, missing).has_value());
        CHECK (scanned.size() == 1);
    }
}
GC_END_EXACT_FLOAT_COMPARE
