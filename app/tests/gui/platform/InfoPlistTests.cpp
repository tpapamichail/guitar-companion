// WP18: the built app bundle's Info.plist and InfoPlist.strings carry the
// microphone usage text in English and Greek (Swift scripts/build-app.sh).
#include <catch2/catch_test_macros.hpp>

#include <juce_core/juce_core.h>

#if JUCE_MAC
namespace
{
juce::File bundle() { return juce::File (GC_APP_BUNDLE); }

/** The value after `<key>name</key>` in an XML Info.plist dictionary. */
juce::XmlElement* valueFor (juce::XmlElement& dict, const juce::String& name)
{
    for (auto* child = dict.getFirstChildElement(); child != nullptr; child = child->getNextElement())
        if (child->hasTagName ("key") && child->getAllSubText() == name)
            return child->getNextElement();
    return nullptr;
}

juce::String stringsEntry (const juce::String& language, const juce::String& key)
{
    const auto file = bundle().getChildFile ("Contents/Resources/" + language + ".lproj/InfoPlist.strings");
    for (const auto& line : juce::StringArray::fromLines (file.loadFileAsString()))
        if (line.trim().startsWith ("\"" + key + "\""))
            return line.fromFirstOccurrenceOf ("= \"", false, false).upToLastOccurrenceOf ("\";", false, false);
    return {};
}
} // namespace

TEST_CASE ("The app's Info.plist describes the microphone use and its languages", "[platform][info-plist]")
{
    const auto plist = juce::XmlDocument::parse (bundle().getChildFile ("Contents/Info.plist"));
    REQUIRE (plist != nullptr);
    auto* dict = plist->getChildByName ("dict");
    REQUIRE (dict != nullptr);

    auto* usage = valueFor (*dict, "NSMicrophoneUsageDescription");
    REQUIRE (usage != nullptr);
    CHECK (usage->getAllSubText()
           == "Guitar Companion listens to your guitar input for the tuner, monitoring and recording takes. "
              "Audio stays on this Mac.");
    auto* region = valueFor (*dict, "CFBundleDevelopmentRegion");
    REQUIRE (region != nullptr);
    CHECK (region->getAllSubText() == "en");
    auto* localizations = valueFor (*dict, "CFBundleLocalizations");
    REQUIRE (localizations != nullptr);
    juce::StringArray languages;
    for (auto* item : localizations->getChildIterator())
        languages.add (item->getAllSubText());
    CHECK (languages == juce::StringArray { "en", "el" });
    auto* category = valueFor (*dict, "LSApplicationCategoryType");
    REQUIRE (category != nullptr);
    CHECK (category->getAllSubText() == "public.app-category.music");
    CHECK (valueFor (*dict, "CFBundleIdentifier")->getAllSubText() == "app.guitarcompanion.GuitarCompanion");
}

TEST_CASE ("The app bundle carries the app icon", "[platform][info-plist]")
{
    // Swift scripts/build-app.sh copies Resources/AppIcon.icns; the JUCE build
    // makes it from the same 1024 px artwork (the Windows .exe gets it too).
    const auto plist = juce::XmlDocument::parse (bundle().getChildFile ("Contents/Info.plist"));
    REQUIRE (plist != nullptr);
    auto* dict = plist->getChildByName ("dict");
    REQUIRE (dict != nullptr);
    auto* icon = valueFor (*dict, "CFBundleIconFile");
    REQUIRE (icon != nullptr);
    auto name = icon->getAllSubText();
    if (! name.endsWith (".icns"))
        name << ".icns";
    CHECK (bundle().getChildFile ("Contents/Resources/" + name).getSize() > 10000);
}

TEST_CASE ("The microphone usage text is localised in English and Greek", "[platform][info-plist]")
{
    CHECK (stringsEntry ("en", "NSMicrophoneUsageDescription")
           == "Guitar Companion listens to your guitar input for the tuner, monitoring and recording takes. "
              "Audio stays on this Mac.");
    CHECK (stringsEntry ("el", "NSMicrophoneUsageDescription")
           == juce::String::fromUTF8 ("Το Guitar Companion ακούει την είσοδο της κιθάρας σας για το κουρδιστήρι, "
                                      "το monitoring και την εγγραφή. Ο ήχος μένει σε αυτό το Mac."));
}
#endif
