#include "gc/hosting/PluginCatalog.h"

#include "gc/hosting/PluginScanProcess.h"

#include <algorithm>

namespace gc::hosting
{
namespace
{
    juce::File currentExecutable()
    {
        return juce::File::getSpecialLocation (juce::File::currentExecutableFile);
    }

    std::optional<std::uint32_t> fourCharCode (const juce::String& text)
    {
        if (text.length() != 4)
            return std::nullopt;
        std::uint32_t code = 0;
        for (int i = 0; i < 4; ++i)
        {
            const auto c = text[i];
            if (c < 0x20 || c > 0x7e)
                return std::nullopt;
            code = (code << 8) | static_cast<std::uint32_t> (c);
        }
        return code;
    }

    bool isEffect (const juce::PluginDescription& d) { return ! d.isInstrument; }
} // namespace

PluginCatalog::PluginCatalog (juce::File cacheFile, juce::File scannerExecutable) : cache (std::move (cacheFile))
{
    juce::addDefaultFormatsToManager (formatsManager);
    if (scannerExecutable == juce::File())
        scannerExecutable = currentExecutable();
    known.setCustomScanner (std::make_unique<OutOfProcessScanner> (scannerExecutable));
    load();
}

PluginCatalog::~PluginCatalog() = default;

std::vector<std::string> PluginCatalog::formats() const
{
    std::vector<std::string> names;
    for (const auto* format : formatsManager.getFormats())
        names.push_back (format->getName().toStdString());
    return names;
}

void PluginCatalog::load()
{
    if (! cache.existsAsFile())
        return;
    if (const auto xml = juce::parseXML (cache))
        known.recreateFromXml (*xml);
}

bool PluginCatalog::save() const
{
    const auto xml = known.createXml();
    if (xml == nullptr || ! cache.getParentDirectory().createDirectory())
        return false;
    // Write a sibling file, then replace: a crash never leaves a half-written cache.
    const auto partial = cache.getSiblingFile (cache.getFileName() + ".partial");
    return xml->writeTo (partial) && partial.moveFileTo (cache);
}

int PluginCatalog::scan (const std::string& formatName, const juce::FileSearchPath& searchPath,
                         const std::function<void (float, const juce::String&)>& progress,
                         const std::function<bool()>& shouldContinue)
{
    auto formatList = formatsManager.getFormats();
    for (int index = 0; index < formatList.size(); ++index)
    {
        auto* format = formatList[index];
        if (! formatName.empty() && format->getName().toStdString() != formatName)
            continue;
        const auto paths = searchPath.getNumPaths() > 0 ? searchPath : format->getDefaultLocationsToSearch();
        // No dead-man's pedal file: the out-of-process scanner already isolates crashes.
        juce::PluginDirectoryScanner scanner (known, *format, paths, true, juce::File(), false);
        juce::String name;
        for (;;)
        {
            if (shouldContinue && ! shouldContinue())
                break;
            name = scanner.getNextPluginFileThatWillBeScanned();
            if (progress)
                progress (scanner.getProgress(), name);
            if (! scanner.scanNextFile (true, name))
                break;
        }
        if (progress)
            progress (1.0f, {});
    }
    save();
    return static_cast<int> (effects().size());
}

bool PluginCatalog::scanFile (const std::string& formatName, const juce::String& fileOrIdentifier)
{
    for (auto* format : formatsManager.getFormats())
    {
        if (format->getName().toStdString() != formatName)
            continue;
        juce::OwnedArray<juce::PluginDescription> found;
        known.scanAndAddFile (fileOrIdentifier, false, found, *format);
        save();
        return ! found.isEmpty();
    }
    return false;
}

std::vector<juce::PluginDescription> PluginCatalog::effects() const
{
    std::vector<juce::PluginDescription> result;
    for (const auto& description : known.getTypes())
        if (isEffect (description))
            result.push_back (description);
    std::stable_sort (result.begin(), result.end(),
                      [] (const auto& a, const auto& b) { return a.name.compareNatural (b.name) < 0; });
    return result;
}

juce::StringArray PluginCatalog::blacklist() const { return known.getBlacklistedFiles(); }

void PluginCatalog::clearBlacklist()
{
    known.clearBlacklistedFiles();
    save();
}

PluginReference PluginCatalog::reference (const juce::PluginDescription& description)
{
    return { description.pluginFormatName.toStdString(), description.createIdentifierString().toStdString() };
}

std::optional<juce::PluginDescription> PluginCatalog::find (const PluginReference& reference) const
{
    for (const auto& description : known.getTypes())
        if (description.pluginFormatName.toStdString() == reference.format
            && description.createIdentifierString().toStdString() == reference.identifier)
            return description;
    return std::nullopt;
}

std::optional<AudioUnitTriple> PluginCatalog::audioUnitTriple (const juce::PluginDescription& description)
{
    // JUCE identifies an Audio Unit as "AudioUnit:<category>/<type>,<subtype>,<manufacturer>".
    if (description.pluginFormatName != "AudioUnit")
        return std::nullopt;
    const auto codes = juce::StringArray::fromTokens (
        description.fileOrIdentifier.fromLastOccurrenceOf ("/", false, false), ",", {});
    if (codes.size() != 3)
        return std::nullopt;
    const auto type = fourCharCode (codes[0]), subtype = fourCharCode (codes[1]),
               manufacturer = fourCharCode (codes[2]);
    if (! type || ! subtype || ! manufacturer)
        return std::nullopt;
    return AudioUnitTriple { *type, *subtype, *manufacturer };
}

std::optional<juce::PluginDescription> PluginCatalog::find (const AudioUnitTriple& triple) const
{
    for (const auto& description : known.getTypes())
        if (audioUnitTriple (description) == triple)
            return description;
    return std::nullopt;
}

std::unique_ptr<juce::AudioPluginInstance> PluginCatalog::createInstance (const juce::PluginDescription& description,
                                                                          double sampleRate, int blockSize,
                                                                          juce::String& error)
{
    error.clear();
    auto instance = formatsManager.createPluginInstance (description, sampleRate, blockSize, error);
    if (instance == nullptr && error.isEmpty())
        error = "The plug-in could not be loaded.";
    return instance;
}
} // namespace gc::hosting
