#pragma once

#include "gc/studio/RigSettings.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gc::hosting
{
/** The effect plug-ins the rig can insert: VST3 on every OS, Audio Units on
    macOS, LV2 on Linux (the formats juce::addDefaultFormatsToManager enables
    with the WP0 flags).

    Scanning loads every plug-in in a child process (PluginScanProcess), so a
    crashing plug-in only lands on the blacklist. Results and the blacklist are
    cached in `<root>/plugins.xml` (juce::KnownPluginList XML). Scans block:
    run scan()/scanFile() on a background thread; everything else belongs to
    the message thread. */
class PluginCatalog
{
public:
    /** @param cacheFile          `<root>/plugins.xml`; loaded now if it exists.
        @param scannerExecutable  a program that understands PluginScanProcess::flag
                                  (default: this executable). */
    explicit PluginCatalog (juce::File cacheFile, juce::File scannerExecutable = {});
    ~PluginCatalog();
    PluginCatalog (const PluginCatalog&) = delete;
    PluginCatalog& operator= (const PluginCatalog&) = delete;

    /** Format names this build hosts ("VST3", "AudioUnit", "LV2"). */
    std::vector<std::string> formats() const;

    /** Scans `formatName` (every format when empty) in `searchPath` (empty = the
        format's default locations; Audio Units ignore it), skipping plug-ins
        already known and unchanged and those on the blacklist, then saves the
        cache. `progress (fraction, current plug-in)` is called from the scanning
        thread; return false from `shouldContinue` to stop early.
        @returns the number of known effect plug-ins afterwards. */
    int scan (const std::string& formatName = {}, const juce::FileSearchPath& searchPath = {},
              const std::function<void (float, const juce::String&)>& progress = {},
              const std::function<bool()>& shouldContinue = {});
    /** Scans one plug-in file or identifier (out of process) and saves the cache.
        @returns false when it crashed, timed out or held no plug-in. */
    bool scanFile (const std::string& formatName, const juce::String& fileOrIdentifier);

    /** Known effect plug-ins (instruments and MIDI effects left out), sorted by name. */
    std::vector<juce::PluginDescription> effects() const;
    /** Files or identifiers whose scan failed (not retried until clearBlacklist()). */
    juce::StringArray blacklist() const;
    void clearBlacklist();

    /** The persisted reference (RigSettings::pluginID) of a plug-in. */
    static PluginReference reference (const juce::PluginDescription& description);
    std::optional<juce::PluginDescription> find (const PluginReference& reference) const;
    /** The Swift app's Audio Unit triple (RigSettings::plugin), for Audio Units only. */
    static std::optional<AudioUnitTriple> audioUnitTriple (const juce::PluginDescription& description);
    std::optional<juce::PluginDescription> find (const AudioUnitTriple& triple) const;

    /** Creates (in process) an instance ready for PluginSlot::load. Message thread.
        @returns nullptr with `error` set when it fails. */
    std::unique_ptr<juce::AudioPluginInstance> createInstance (const juce::PluginDescription& description,
                                                               double sampleRate, int blockSize,
                                                               juce::String& error);

    /** For WP17's plug-in list UI (juce::PluginListComponent). */
    juce::AudioPluginFormatManager& formatManager() noexcept { return formatsManager; }
    juce::KnownPluginList& knownPlugins() noexcept { return known; }

    /** Writes the cache now. @returns false when the file cannot be written. */
    bool save() const;

private:
    void load();

    juce::File cache;
    juce::AudioPluginFormatManager formatsManager;
    juce::KnownPluginList known;
};
} // namespace gc::hosting
