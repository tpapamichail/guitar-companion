#pragma once

#include <string>
#include <vector>

namespace gc::hosting
{
/** Names of the plug-in formats this build can host on the current OS
    (VST3 everywhere, AudioUnit on macOS, LV2 on Linux), as JUCE names them. */
std::vector<std::string> supportedPluginFormatNames();
} // namespace gc::hosting
