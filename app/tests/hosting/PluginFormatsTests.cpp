#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_vector.hpp>

#include <juce_audio_processors/juce_audio_processors.h>

#include "gc/hosting/PluginFormats.h"

using Catch::Matchers::VectorContains;

TEST_CASE ("supportedPluginFormatNames lists the formats of this OS", "[hosting]")
{
    const auto names = gc::hosting::supportedPluginFormatNames();
    CHECK_THAT (names, VectorContains (std::string ("VST3")));
#if JUCE_MAC
    CHECK_THAT (names, VectorContains (std::string ("AudioUnit")));
#endif
#if JUCE_LINUX
    CHECK_THAT (names, VectorContains (std::string ("LV2")));
#endif
}

TEST_CASE ("the test gain plug-in is found by the VST3 format", "[hosting]")
{
    const juce::File bundle (GC_TEST_PLUGIN_VST3);
    INFO ("plug-in bundle: " << bundle.getFullPathName());
    REQUIRE (bundle.exists());

    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile (found, bundle.getFullPathName());
    REQUIRE (found.size() == 1);
    CHECK (found[0]->name == "GC Test Gain");
}
