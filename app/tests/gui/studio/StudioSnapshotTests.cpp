// Headless renders of the guitar window and the settings window in light and
// dark, English and Greek (kept in GC_SNAPSHOT_DIR for inspection when set).
#include <catch2/catch_test_macros.hpp>

#include "StudioUiTestSupport.h"
#include "app/StudioTestSupport.h"

#include "gc/gui/GuitarCompanionApplication.h"
#include "gc/gui/Snapshot.h"
#include "gc/gui/settings/SettingsComponent.h"
#include "hosting/TestAudioDevice.h"
#include "gc/gui/Theme.h"
#include "gc/gui/studio/GuitarPanel.h"
#include "gc/gui/studio/StudioWindows.h"
#include "gc/gui/studio/TakesView.h"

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

TEST_CASE ("Snapshots: the takes card", "[gui][studio][snapshot]")
{
    gc::gui::ThemeController theme ([] { return false; });
    for (const auto* language : { "en", "el" })
    {
        Language scoped (language);
        gc::test::StudioFixture f;
        const auto song = f.loadedSong();
        gc::gui::TakesView view (f.app(), *f.studio, song.id);
        view.setExpanded (true);
        view.setSize (720, view.preferredHeight());
        snapshot (view, theme, juce::String ("takes-empty-") + language);

        auto current = *f.app().song (song.id);
        for (int i = 0; i < 2; ++i)
        {
            gc::Take take;
            take.id = gc::Uuid::random();
            take.name = i == 0 ? "Take 1" : "Solo";
            take.fileName = gc::LibraryManager::relativeTakePath (take.id);
            take.date = f.clock;
            take.start = 12.5 + i * 30;
            take.end = 41 + i * 30;
            take.rate = i == 0 ? 1.0 : 0.75;
            take.volume = i == 0 ? 1.0f : 0.6f;
            take.isMuted = i == 1;
            current.takes.push_back (take);
        }
        f.app().save (current);
        snapshot (view, theme, juce::String ("takes-") + language);
    }
}

TEST_CASE ("Snapshots: the guitar window scrolls its panel", "[gui][studio][snapshot]")
{
    gc::gui::ThemeController theme ([] { return false; });
    Language scoped ("en");
    gc::test::StudioFixture f;
    gc::gui::GuitarWindow window (*f.studio, [] {});
    auto& content = window.content();
    content.setSize (400, 560); // the minimum height: the panel scrolls
    CHECK (window.panel().getWidth() < 400); // room for the vertical scroll bar
    CHECK (window.panel().getHeight() > 560);
    snapshot (content, theme, "5-studio-window-min");
}

TEST_CASE ("Snapshots: the settings window", "[gui][settings][snapshot]")
{
    gc::gui::ThemeController theme ([] { return false; });
    for (const auto* code : { "en", "el" })
    {
        gc::test::AppFixture f;
        gc::persist::SettingsStore store { f.root.child ("settings.json") };
        gc::persist::LanguageSettings language { store, gc::Localization::shared(), "en" };
        gc::persist::AppearanceSettings appearance { store, [] (auto) {} };
        Language scoped (code);
        gc::hosting::AudioHost host { f.engine, gc::test::manualDeviceTypes() };
        REQUIRE (host.open().isEmpty());
        f.worker->catalog[2].isInstalled = false;
        f.app().connectWorker();
        f.executor.drain();
        gc::gui::SettingsContext context { language, appearance, &f.app(), &host, {} };
        gc::gui::SettingsComponent settings (context);
        settings.setSize (520, settings.preferredHeight());
        snapshot (settings, theme, juce::String ("settings-") + code);
        host.close();
    }
}
