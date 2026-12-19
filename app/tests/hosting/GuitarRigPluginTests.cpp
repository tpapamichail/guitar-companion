// Port of GuitarRigTests.swift `insertsAnAudioUnitPlugin` (WP9's part of that
// file): a plug-in found by the catalog, loaded into the PluginSlot and
// inserted after the rig's built-in effects. macOS uses Apple's AULowpass like
// the Swift test; every OS runs the same check with the gc_test_plugin VST3.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "HostingTestSupport.h"
#include "support/AudioTestSupport.h"

#include "gc/hosting/PluginCatalog.h"
#include "gc/hosting/PluginSlot.h"
#include "gc/studio/RigChain.h"

#include <cmath>
#include <functional>

using Catch::Approx;
using gc::hosting::PluginCatalog;
using gc::hosting::PluginSlot;
using gc::studio::RigChain;

namespace
{
constexpr double rate = 48000;

/** Renders one second of a sine through a flat rig; `setUp` may insert things first. */
juce::AudioBuffer<float> render (double frequency, PluginSlot* slot = nullptr)
{
    RigChain rig;
    gc::RigSettings flat;
    flat.outputVolume = 1;
    rig.setSettings (flat);
    if (slot != nullptr)
        rig.setInsert (slot);
    int position = 0;
    auto out = rig.renderOffline (
        [&] (float* destination, int count)
        {
            for (int i = 0; i < count; ++i)
                destination[i] = gc::test::sine (frequency, 0.2f, position + i, rate);
            position += count;
        },
        1.0);
    rig.setInsert (nullptr);
    return std::move (out.monitor);
}

double magnitude (const juce::AudioBuffer<float>& b, double frequency)
{
    const int n = b.getNumSamples();
    return gc::test::toneAmplitude (b, 0, frequency, rate, n / 2, n);
}
} // namespace

TEST_CASE ("GuitarRig: inserts a VST3 plug-in", "[hosting][rig][plugin]")
{
    gc::test::TempDirectory dir;
    PluginCatalog catalog (dir / "plugins.xml", gc::test::pluginScanner());
    REQUIRE (catalog.scanFile ("VST3", gc::test::testPluginBundle().getFullPathName()));
    const auto description = catalog.find (PluginCatalog::reference (gc::test::testPluginDescription()));
    REQUIRE (description.has_value());

    const auto plain = magnitude (render (1000), 1000);
    PluginSlot slot;
    juce::String error;
    auto instance = catalog.createInstance (*description, rate, 1024, error);
    REQUIRE (instance != nullptr);
    instance->getParameters()[0]->setValueNotifyingHost (0.25f); // gain 0.5
    REQUIRE (slot.load (std::move (instance)));
    const auto processed = magnitude (render (1000, &slot), 1000);
    CHECK (20 * std::log10 (processed / plain) == Approx (-6.02).margin (0.05));
}

#if JUCE_MAC
TEST_CASE ("GuitarRig: inserts an Audio Unit plug-in", "[hosting][rig][plugin][au]")
{
    // Apple's AULowpass: kAudioUnitType_Effect / kAudioUnitSubType_LowPassFilter / Apple.
    const gc::AudioUnitTriple lowpass { 'aufx', 'lpas', 'appl' };

    juce::AudioUnitPluginFormat format;
    juce::String identifier;
    for (const auto& id : format.searchPathsForPlugins ({}, false, false))
        if (id.endsWith ("lpas,appl"))
            identifier = id;
    REQUIRE (identifier.isNotEmpty());

    gc::test::TempDirectory dir;
    PluginCatalog catalog (dir / "plugins.xml", gc::test::pluginScanner());
    REQUIRE (catalog.scanFile ("AudioUnit", identifier));
    const auto description = catalog.find (lowpass);
    REQUIRE (description.has_value());
    CHECK (PluginCatalog::audioUnitTriple (*description) == lowpass);

    const auto plain = magnitude (render (8000), 8000);
    juce::String error;
    auto instance = catalog.createInstance (*description, rate, 1024, error);
    REQUIRE (instance != nullptr);
    juce::AudioProcessorParameter* cutoff = nullptr;
    for (auto* parameter : instance->getParameters())
        if (parameter->getName (64).containsIgnoreCase ("cutoff"))
            cutoff = parameter;
    REQUIRE (cutoff != nullptr);
    // Find the normalised value whose display is 500 Hz (the display is monotonic).
    float low = 0, high = 1;
    for (int i = 0; i < 40; ++i)
    {
        const auto middle = (low + high) / 2;
        (cutoff->getText (middle, 64).getDoubleValue() < 500 ? low : high) = middle;
    }
    cutoff->setValueNotifyingHost (high);
    INFO ("cutoff: " << cutoff->getCurrentValueAsText());

    PluginSlot slot;
    REQUIRE (slot.load (std::move (instance)));
    const auto filtered = magnitude (render (8000, &slot), 8000);
    CHECK (20 * std::log10 (filtered / plain) < -20);
}
#endif
