// Headless renders of the guitar window and the settings window in light and
// dark, English and Greek (kept in GC_SNAPSHOT_DIR for inspection when set).
#include <catch2/catch_test_macros.hpp>

#include "StudioUiTestSupport.h"
#include "app/StudioTestSupport.h"

#include "gc/gui/GuitarCompanionApplication.h"
#include "gc/gui/Snapshot.h"
#include "gc/gui/Theme.h"
#include "gc/gui/studio/GuitarPanel.h"

namespace
{
/** Writes `<name>-light/-dark.png` and checks they are the panel's size. */
void snapshot (juce::Component& component, gc::gui::ThemeController& theme, const juce::String& name)
{
    gc::test::TempDir temp;
    const auto files = gc::gui::writeThemedSnapshots (component, theme, temp.file(), name);
    REQUIRE (files.size() == 2);
    for (const auto& file : files)
    {
        const auto image = juce::ImageFileFormat::loadFrom (file);
        REQUIRE (image.isValid());
        CHECK (image.getWidth() == component.getWidth() * 2);
        const auto dir = juce::SystemStats::getEnvironmentVariable ("GC_SNAPSHOT_DIR", {});
        if (dir.isNotEmpty())
            file.copyFileTo (juce::File (dir).getChildFile (file.getFileName()));
    }
}

struct Language
{
    juce::String previous = gc::Localization::shared().language();
    explicit Language (const juce::String& code)
    {
        auto& strings = gc::Localization::shared();
        if (! strings.hasTranslations ("el"))
            gc::gui::loadBundledTranslations (strings);
        strings.setLanguage (code);
    }
    ~Language() { gc::Localization::shared().setLanguage (previous); }
};
} // namespace

TEST_CASE ("Snapshots: the guitar window", "[gui][studio][snapshot]")
{
    gc::gui::ThemeController theme ([] { return false; });
    for (const auto* language : { "en", "el" })
    {
        Language scoped (language);
        gc::test::StudioFixture f;
        f.audio.scanResult = { { { "VST3", "gain" }, "GC Test Gain", "Guitar Companion" } };
        gc::gui::GuitarPanel panel (*f.studio);
        panel.setSize (400, panel.preferredHeight());
        snapshot (panel, theme, juce::String ("5-studio-off-") + language);

        f.studio->setInput (true);
        f.audio.tunerUpdates = { { gc::studio::DetectedPitch { 111, 0.95 }, 0.45f } };
        f.studio->poll();
        snapshot (panel, theme, juce::String ("5-studio-") + language);

        f.studio->scanPlugins();
        f.executor.drain();
        auto s = f.studio->settings().applyingTone (gc::RigSettings::Preset::lead);
        s.delayMix = 0.25f;
        f.studio->setSettings (s);
        f.studio->loadPlugin (gc::PluginReference { "VST3", "gain" });
        f.audio.tunerUpdates = { { gc::studio::DetectedPitch { 81, 0.95 }, 1.0f } };
        f.studio->poll();
        for (const auto* id : { "deviceDisclosure", "pluginDisclosure", "recordingDisclosure" })
            gc::test::click (gc::test::child<juce::Button> (panel, id));
        snapshot (panel, theme, juce::String ("5-studio-open-") + language);
    }
}
