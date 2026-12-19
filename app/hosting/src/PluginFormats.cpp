#include "gc/hosting/PluginFormats.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace gc::hosting
{
std::vector<std::string> supportedPluginFormatNames()
{
    juce::AudioPluginFormatManager manager;
    juce::addDefaultFormatsToManager (manager);

    std::vector<std::string> names;
    for (const auto* format : manager.getFormats())
        names.push_back (format->getName().toStdString());
    return names;
}
} // namespace gc::hosting
