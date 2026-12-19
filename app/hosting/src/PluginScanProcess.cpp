#include "gc/hosting/PluginScanProcess.h"

#include "gc/process/ChildProcess.h"

#include <chrono>
#include <memory>

namespace gc::hosting
{
namespace PluginScanProcess
{
    std::optional<int> runChild (const juce::StringArray& arguments)
    {
        if (arguments.isEmpty() || arguments[0] != flag)
            return std::nullopt;
        if (arguments.size() != 4)
            return 1;
        const auto& formatName = arguments[1];
        const auto& fileOrIdentifier = arguments[2];
        const juce::File result (arguments[3]);

        juce::AudioPluginFormatManager formats;
        juce::addDefaultFormatsToManager (formats);
        juce::AudioPluginFormat* format = nullptr;
        for (auto* candidate : formats.getFormats())
            if (candidate->getName() == formatName)
                format = candidate;
        if (format == nullptr)
            return 1;

        juce::OwnedArray<juce::PluginDescription> found;
        format->findAllTypesForFile (found, fileOrIdentifier);

        juce::XmlElement xml ("PLUGINS");
        for (const auto* description : found)
            xml.addChildElement (description->createXml().release());
        return xml.writeTo (result) ? 0 : 1;
    }

    Outcome scan (const juce::File& scanner, const juce::String& formatName, const juce::String& fileOrIdentifier,
                  int timeoutMs, const std::function<bool()>& shouldCancel)
    {
        Outcome outcome;
        const auto result = juce::File::createTempFile (".xml");
        struct Cleanup
        {
            juce::File file;
            ~Cleanup() { file.deleteFile(); }
        } cleanup { result };

        process::ProcessSpec spec;
        spec.executable = scanner;
        spec.arguments = { flag, formatName.toStdString(), fileOrIdentifier.toStdString(),
                           result.getFullPathName().toStdString() };
        spec.standardInput = process::ProcessSpec::Input::none;
        spec.standardOutput = process::ProcessSpec::Output::discard;
        spec.standardError = process::ProcessSpec::Errors::discard;

        std::unique_ptr<process::ChildProcess> child;
        try
        {
            if (! scanner.existsAsFile())
                throw process::ProcessError ("no scanner");
            child = std::make_unique<process::ChildProcess> (spec);
        }
        catch (const process::ProcessError&)
        {
            outcome.status = Outcome::Status::couldNotStart;
            return outcome;
        }

        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds (timeoutMs);
        for (;;)
        {
            if (shouldCancel && shouldCancel())
            {
                child->kill();
                child->waitForExit();
                outcome.status = Outcome::Status::cancelled;
                return outcome;
            }
            if (const auto status = child->waitForExit (50))
            {
                outcome.exitStatus = status;
                break;
            }
            if (std::chrono::steady_clock::now() >= deadline)
            {
                child->kill();
                child->waitForExit();
                outcome.status = Outcome::Status::timedOut;
                return outcome;
            }
        }

        if (*outcome.exitStatus != 0)
            return outcome; // failed
        const auto xml = juce::parseXML (result);
        if (xml == nullptr || ! xml->hasTagName ("PLUGINS"))
            return outcome;
        for (const auto* element : xml->getChildIterator())
        {
            juce::PluginDescription description;
            if (description.loadFromXml (*element))
                outcome.found.push_back (description);
        }
        outcome.status = Outcome::Status::scanned;
        return outcome;
    }
} // namespace PluginScanProcess

OutOfProcessScanner::OutOfProcessScanner (juce::File scannerExecutable, int timeoutMs)
    : scanner (std::move (scannerExecutable)), timeout (timeoutMs)
{
}

bool OutOfProcessScanner::findPluginTypesFor (juce::AudioPluginFormat& format,
                                              juce::OwnedArray<juce::PluginDescription>& result,
                                              const juce::String& fileOrIdentifier)
{
    const auto outcome = PluginScanProcess::scan (scanner, format.getName(), fileOrIdentifier, timeout,
                                                  [this] { return shouldExit(); });
    for (const auto& description : outcome.found)
        result.add (new juce::PluginDescription (description));
    // A cancelled scan is not the plug-in's fault: do not blacklist it.
    return outcome.status == PluginScanProcess::Outcome::Status::scanned
           || outcome.status == PluginScanProcess::Outcome::Status::cancelled;
}
} // namespace gc::hosting
