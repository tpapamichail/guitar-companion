#include "gc/gui/platform/SwiftPreferences.h"

#include "gc/studio/PitchDetector.h"

#include <cmath>

#if JUCE_MAC
 #include <CoreFoundation/CoreFoundation.h>
#endif

namespace gc::gui::platform
{
namespace
{
constexpr const char* languageKey = "appLanguage";
constexpr const char* appearanceKey = "appAppearance";
constexpr const char* tunerKey = "tunerReference";
constexpr const char* rigKey = "rigSettings";

#if JUCE_MAC
/** Owns a CoreFoundation reference (Create/Copy rule). */
template <typename Ref>
struct CFHolder
{
    explicit CFHolder (Ref r = nullptr) : ref (r) {}
    ~CFHolder()
    {
        if (ref != nullptr)
            CFRelease (ref);
    }
    CFHolder (const CFHolder&) = delete;
    CFHolder& operator= (const CFHolder&) = delete;
    Ref ref;
};

CFHolder<CFStringRef> cfString (const char* text)
{
    return CFHolder<CFStringRef> (CFStringCreateWithCString (kCFAllocatorDefault, text, kCFStringEncodingUTF8));
}

/** Reads the four keys from `lookup (key)` (a borrowed reference or nullptr). */
template <typename Lookup>
SwiftPreferences readKeys (Lookup&& lookup)
{
    SwiftPreferences prefs;
    if (auto value = lookup (languageKey); value != nullptr && CFGetTypeID (value) == CFStringGetTypeID())
        prefs.appLanguage = juce::String::fromCFString ((CFStringRef) value).toStdString();
    if (auto value = lookup (appearanceKey); value != nullptr && CFGetTypeID (value) == CFStringGetTypeID())
        prefs.appAppearance = juce::String::fromCFString ((CFStringRef) value).toStdString();
    if (auto value = lookup (tunerKey); value != nullptr && CFGetTypeID (value) == CFNumberGetTypeID())
    {
        double number = 0;
        if (CFNumberGetValue ((CFNumberRef) value, kCFNumberDoubleType, &number))
            prefs.tunerReference = number;
    }
    if (auto value = lookup (rigKey); value != nullptr && CFGetTypeID (value) == CFDataGetTypeID())
    {
        const auto data = (CFDataRef) value;
        prefs.rigSettings = std::string (reinterpret_cast<const char*> (CFDataGetBytePtr (data)),
                                         static_cast<size_t> (CFDataGetLength (data)));
    }
    return prefs;
}

bool isEmpty (const SwiftPreferences& p)
{
    return ! p.appLanguage && ! p.appAppearance && ! p.tunerReference && ! p.rigSettings;
}
#endif

std::optional<std::string> validLanguage (const std::optional<std::string>& value)
{
    if (value == "el" || value == "en")
        return value;
    return std::nullopt;
}

std::optional<std::string> validAppearance (const std::optional<std::string>& value)
{
    if (value == "light" || value == "dark")
        return value;
    return std::nullopt;
}

std::optional<RigSettings> validRig (const std::optional<std::string>& json)
{
    if (! json)
        return std::nullopt;
    const auto parsed = nlohmann::json::parse (*json, nullptr, false);
    if (parsed.is_discarded())
        return std::nullopt;
    try
    {
        return decodeRigSettings (parsed);
    }
    catch (const std::exception&)
    {
        return std::nullopt;
    }
}

juce::String fourCharCode (std::uint32_t code)
{
    juce::String text;
    for (int shift = 24; shift >= 0; shift -= 8)
        text += juce::String::charToString (static_cast<juce::juce_wchar> ((code >> shift) & 0xffu));
    return text;
}
} // namespace

std::optional<SwiftPreferences> readSwiftPreferences (const juce::File& plist)
{
#if JUCE_MAC
    juce::MemoryBlock bytes;
    if (! plist.existsAsFile() || ! plist.loadFileAsData (bytes))
        return std::nullopt;
    CFHolder<CFDataRef> data (CFDataCreate (kCFAllocatorDefault, static_cast<const UInt8*> (bytes.getData()),
                                            static_cast<CFIndex> (bytes.getSize())));
    if (data.ref == nullptr)
        return std::nullopt;
    CFHolder<CFPropertyListRef> list (
        CFPropertyListCreateWithData (kCFAllocatorDefault, data.ref, kCFPropertyListImmutable, nullptr, nullptr));
    if (list.ref == nullptr || CFGetTypeID (list.ref) != CFDictionaryGetTypeID())
        return std::nullopt;
    const auto dictionary = (CFDictionaryRef) list.ref;
    return readKeys ([dictionary] (const char* key) -> CFTypeRef {
        const auto name = cfString (key);
        return CFDictionaryGetValue (dictionary, name.ref);
    });
#else
    juce::ignoreUnused (plist);
    return std::nullopt;
#endif
}

std::optional<SwiftPreferences> readSwiftPreferencesDomain (const juce::String& domain)
{
#if JUCE_MAC
    const auto application = cfString (domain.toRawUTF8());
    std::vector<std::unique_ptr<CFHolder<CFPropertyListRef>>> values; // keeps the copies alive while reading
    auto prefs = readKeys ([&] (const char* key) -> CFTypeRef {
        const auto name = cfString (key);
        values.push_back (std::make_unique<CFHolder<CFPropertyListRef>> (
            CFPreferencesCopyAppValue (name.ref, application.ref)));
        return values.back()->ref;
    });
    if (isEmpty (prefs))
        return std::nullopt;
    return prefs;
#else
    juce::ignoreUnused (domain);
    return std::nullopt;
#endif
}

SwiftImportResult importSwiftPreferences (persist::SettingsStore& settings,
                                          const std::optional<SwiftPreferences>& preferences)
{
    SwiftImportResult result;
    if (settings.contains (swiftImportMarkerKey))
        return result;
    result.performed = true;

    const auto put = [&] (const char* key, nlohmann::json value) {
        if (settings.contains (key))
            return;
        settings.set (key, std::move (value));
        result.importedKeys.emplace_back (key);
    };

    if (preferences)
    {
        if (const auto language = validLanguage (preferences->appLanguage))
            put (languageKey, *language);
        if (const auto appearance = validAppearance (preferences->appAppearance))
            put (appearanceKey, *appearance);
        if (preferences->tunerReference && std::isfinite (*preferences->tunerReference))
            put (tunerKey, studio::TunerReading::clampReference (*preferences->tunerReference));
        if (const auto rig = validRig (preferences->rigSettings); rig && ! settings.contains (rigKey))
        {
            put (rigKey, encodeRigSettings (*rig));
            if (rig->plugin && ! rig->pluginID)
                result.legacyPlugin = rig->plugin;
        }
    }
    settings.set (swiftImportMarkerKey, true);
    return result;
}

juce::String audioUnitIdentifier (const AudioUnitTriple& triple)
{
    // Same categories as JUCE's AudioUnitFormatHelpers::createPluginIdentifier.
    const auto type = fourCharCode (triple.type);
    juce::String category;
    if (type == "aumu")
        category = "Synths/";
    else if (type == "aumf" || type == "aufx")
        category = "Effects/";
    else if (type == "augn")
        category = "Generators/";
    else if (type == "aupn")
        category = "Panners/";
    else if (type == "aumx")
        category = "Mixers/";
    else if (type == "aumi")
        category = "MidiEffects/";
    return "AudioUnit:" + category + type + "," + fourCharCode (triple.subtype) + "," + fourCharCode (triple.manufacturer);
}

std::optional<PluginReference> resolveLegacyPlugin (
    const AudioUnitTriple& triple, const std::function<std::optional<PluginReference> (const AudioUnitTriple&)>& find,
    const std::function<void (const juce::String&)>& scan)
{
    if (auto known = find (triple))
        return known;
    scan (audioUnitIdentifier (triple));
    return find (triple);
}
} // namespace gc::gui::platform
