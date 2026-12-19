#pragma once

#include "gc/persist/SettingsStore.h"
#include "gc/studio/RigSettings.h"

#include <juce_core/juce_core.h>

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace gc::gui::platform
{
/** The UserDefaults domain of the Swift app (its bundle identifier). */
inline constexpr const char* swiftPreferencesDomain = "app.guitarcompanion.GuitarCompanion";

/** settings.json key set once the Swift preferences were imported (or found missing). */
inline constexpr const char* swiftImportMarkerKey = "importedSwiftPreferences";

/** The Swift app's UserDefaults values the JUCE app takes over (plan §4.7).
    Each value is kept only when it has the type the Swift app writes;
    `rigSettings` holds the raw bytes of its JSON `Data`. */
struct SwiftPreferences
{
    std::optional<std::string> appLanguage;
    std::optional<std::string> appAppearance;
    std::optional<double> tunerReference;
    std::optional<std::string> rigSettings;
};

/** Reads a UserDefaults property list file (XML or binary) with CoreFoundation.
    Read only: the file is never changed. Nothing on other OSes, or when the
    file is missing or not a dictionary property list. */
std::optional<SwiftPreferences> readSwiftPreferences (const juce::File& plist);

/** Reads `domain` through CFPreferences (the live UserDefaults of the Swift
    app, read only). Nothing on other OSes or when none of the keys is set. */
std::optional<SwiftPreferences> readSwiftPreferencesDomain (const juce::String& domain = swiftPreferencesDomain);

struct SwiftImportResult
{
    /** False when the import already happened on an earlier launch. */
    bool performed = false;
    /** The settings.json keys written. */
    std::vector<std::string> importedKeys;
    /** The Swift Audio Unit (`rigSettings.plugin`) still to be resolved to a
        `pluginID` once the plug-in catalog exists (see resolveLegacyPlugin). */
    std::optional<AudioUnitTriple> legacyPlugin;
};

/** One-time import of the Swift preferences into the JUCE settings.

    Runs only while `swiftImportMarkerKey` is absent and then sets it, so it
    happens once even when `preferences` is empty. Values the JUCE settings
    already hold are kept; invalid Swift values are skipped (`appLanguage`
    `el`|`en`, `appAppearance` `light`|`dark`, a finite `tunerReference`
    limited to the tuner's range, `rigSettings` that decode as RigSettings —
    stored as the JSON object the JUCE app writes, the `plugin` triple kept).
    @throws std::runtime_error when settings.json cannot be written. */
SwiftImportResult importSwiftPreferences (persist::SettingsStore& settings,
                                          const std::optional<SwiftPreferences>& preferences);

/** JUCE's identifier of an Audio Unit (`PluginDescription::fileOrIdentifier`),
    e.g. "AudioUnit:Effects/aufx,dely,appl". */
juce::String audioUnitIdentifier (const AudioUnitTriple& triple);

/** Finds the plug-in reference of the Swift app's Audio Unit: `find` first
    (the cached catalog); when it is unknown, `scan (audioUnitIdentifier)`
    (blocking, out of process) and `find` again. Nothing when it is not installed. */
std::optional<PluginReference> resolveLegacyPlugin (
    const AudioUnitTriple& triple,
    const std::function<std::optional<PluginReference> (const AudioUnitTriple&)>& find,
    const std::function<void (const juce::String& identifier)>& scan);
} // namespace gc::gui::platform
