// WP18: the Swift app's Audio Unit triple becomes the JUCE studio's pluginID
// (Apple's AULowpass, installed on every Mac, scanned out of process).
#include <catch2/catch_test_macros.hpp>

#include "app/AppControllerTestSupport.h"
#include "hosting/HostingTestSupport.h"
#include "hosting/TestAudioDevice.h"

#include "gc/gui/platform/LegacyPlugin.h"

#if JUCE_MAC
namespace
{
struct RuntimeFixture : gc::test::AppFixture
{
    gc::persist::SettingsStore settings { root.child ("settings.json") };
    std::unique_ptr<gc::gui::StudioRuntime> runtime;

    RuntimeFixture()
    {
        gc::gui::StudioRuntimeOptions options;
        options.deviceTypes = gc::test::manualDeviceTypes();
        options.pluginScanner = gc::test::pluginScanner();
        options.studio.temporaryDirectory = root.child ("tmp");
        runtime = std::make_unique<gc::gui::StudioRuntime> (app(), settings, executor, nullptr, std::move (options));
    }
    ~RuntimeFixture() { runtime.reset(); }
};
} // namespace

TEST_CASE ("The Swift Audio Unit becomes the studio's plug-in", "[platform][swift-import][au]")
{
    RuntimeFixture f;
    const gc::AudioUnitTriple lowpass { 'aufx', 'lpas', 'appl' };

    const auto reference = gc::gui::platform::adoptLegacyPlugin (lowpass, *f.runtime);

    REQUIRE (reference.has_value());
    CHECK (reference->format == "AudioUnit");
    CHECK (f.runtime->studio().settings().pluginID == reference);
    const auto saved = gc::decodeRigSettings (*f.settings.get ("rigSettings"));
    CHECK (saved.pluginID == reference);
    CHECK (f.runtime->studio().pluginName().has_value()); // the plug-in list knows it
}

TEST_CASE ("A Swift Audio Unit that is not installed is left alone", "[platform][swift-import][au]")
{
    RuntimeFixture f;
    const gc::AudioUnitTriple missing { 'aufx', 'zzzz', 'Nope' };

    CHECK_FALSE (gc::gui::platform::adoptLegacyPlugin (missing, *f.runtime).has_value());
    CHECK_FALSE (f.runtime->studio().settings().pluginID.has_value());
}
#endif
