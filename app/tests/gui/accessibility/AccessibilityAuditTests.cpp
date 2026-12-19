// Every control a screen reader reaches has a name (SwiftUI gave the Swift app
// labels for free: a Button/Toggle/Picker/Slider is announced by its label,
// an icon-only one by its accessibilityLabel). Walks whole views in realistic
// states, in English and Greek.
#include <catch2/catch_test_macros.hpp>

#include "AccessibilityTestSupport.h"
#include "app/StudioTestSupport.h"
#include "gui/library/GuiTestSupport.h"
#include "gui/lyrics/PracticeFixture.h"
#include "gui/studio/StudioUiTestSupport.h"
#include "hosting/HostingTestSupport.h"
#include "hosting/TestAudioDevice.h"

#include "gc/gui/AppControllerCommands.h"
#include "gc/gui/AppWiring.h"
#include "gc/gui/CommandRegistry.h"
#include "gc/gui/studio/StudioRuntime.h"

#include "gc/gui/detail/DetailViews.h"
#include "gc/gui/library/RootComponent.h"
#include "gc/gui/library/Statistics.h"
#include "gc/gui/lyrics/LyricsEditor.h"
#include "gc/gui/settings/SettingsComponent.h"
#include "gc/gui/studio/GuitarPanel.h"
#include "gc/gui/studio/TakesView.h"

using namespace gc;
using namespace gc::test;

namespace
{
void requireAllNamed (juce::Component& root)
{
    const auto unnamed = unnamedControls (root);
    for (const auto& control : unnamed)
        UNSCOPED_INFO ("unnamed: " << control);
    CHECK (unnamed.empty());
}

Take silentTake (AppFixture& f, const Song& song, const std::string& name)
{
    Take take;
    take.id = Uuid::random();
    take.name = name;
    take.fileName = LibraryManager::relativeTakePath (take.id);
    take.date = Date::now();
    take.start = 1;
    take.end = 5;
    take.rate = 1;
    writeSignal (f.paths.songDirectory (song.id).getChildFile (take.fileName), 6, [] (int) { return 0.0f; });
    auto current = *f.app().song (song.id);
    current.takes.push_back (take);
    f.app().save (current);
    return take;
}
} // namespace

TEST_CASE ("Accessibility: the audit finds an unnamed icon button", "[gui][accessibility]")
{
    juce::Component root;
    juce::TextButton unnamed, named ("Play");
    juce::ShapeButton icon ("save", {}, {}, {});
    icon.setComponentID ("save");
    juce::Slider slider;
    slider.setTitle ("Volume");
    for (auto* c : std::initializer_list<juce::Component*> { &unnamed, &named, &slider, &icon })
    {
        c->setBounds (0, 0, 40, 20);
        root.addAndMakeVisible (c);
    }
    OnDesktop desktop (root);
    CHECK (unnamedControls (root).size() == 2);
}

TEST_CASE ("Accessibility: every control of the main window has a name", "[gui][accessibility]")
{
    for (const auto* language : { "en", "el" })
    {
        ScopedLanguage scoped (language);
        PracticeFixture f;
        f.app().toggleFavorite (f.song);
        f.addSong ("Second Song");
        f.executor.drain();
        persist::SettingsStore settingsStore (f.root.child ("settings.json"));
        gui::AppControllerCommands handler (f.app());
        gui::CommandRegistry registry (handler);
        handler.attach (registry);
        gui::StudioRuntimeOptions options;
        options.deviceTypes = manualDeviceTypes();
        options.pluginScanner = pluginScanner();
        options.studio.temporaryDirectory = f.root.child ("tmp");
        auto runtime = std::make_unique<gui::StudioRuntime> (f.app(), settingsStore, f.executor, &registry, std::move (options));
        FakeDialogs dialogs;
        auto root = std::make_unique<gui::RootComponent> (f.app(), dialogs, gui::makeAppViewSlots (&registry, runtime.get(), [] {}));
        f.app().selectSong (f.song.id);
        f.app().loadPlayer (*f.app().song (f.song.id));
        f.executor.drain();
        OnDesktop desktop (*root);
        INFO ("language " << language << ", practice view");
        requireAllNamed (*root);

        // A saved loop, active: the loop controls and the saved-loop rows show.
        f.app().seek (2);
        f.app().markLoopStart();
        f.app().seek (6);
        f.app().markLoopEnd();
        f.app().saveCurrentLoop();
        f.executor.drain();
        INFO ("loop");
        requireAllNamed (*root);

        f.app().setPracticeDisplay (app::PracticeDisplay::lyrics);
        f.executor.drain();
        INFO ("lyrics");
        requireAllNamed (*root);

        f.app().setPracticeDisplay (app::PracticeDisplay::songbook);
        f.executor.drain();
        INFO ("songbook");
        requireAllNamed (*root);

        f.app().setFocusMode (true);
        f.executor.drain();
        INFO ("focus mode");
        requireAllNamed (*root);
        // Leaving the scope takes the root off the desktop, then deletes it
        // before the studio runtime (declaration order).
    }
}

TEST_CASE ("Accessibility: every control of the guitar window and the takes card has a name", "[gui][accessibility]")
{
    for (const auto* language : { "en", "el" })
    {
        ScopedLanguage scoped (language);
        StudioFixture f;
        f.audio.scanResult = { { { "VST3", "gain" }, "GC Test Gain", "Guitar Companion" } };
        const auto song = f.loadedSong();
        silentTake (f, song, "Take 1");
        f.executor.drain();
        gui::GuitarPanel panel (*f.studio);
        panel.setSize (400, panel.preferredHeight());
        f.studio->setInput (true);
        f.audio.tunerUpdates = { { studio::DetectedPitch { 111, 0.95 }, 0.45f } };
        f.studio->poll();
        for (const auto* id : { "deviceDisclosure", "pluginDisclosure", "recordingDisclosure" })
            click (child<juce::Button> (panel, id));
        OnDesktop desktop (panel);
        INFO ("language " << language << ", guitar panel");
        requireAllNamed (panel);

        gui::TakesView takes (f.app(), *f.studio, song.id);
        takes.setExpanded (true);
        takes.setSize (720, takes.preferredHeight());
        OnDesktop takesOnDesktop (takes);
        INFO ("takes");
        requireAllNamed (takes);
    }
}

TEST_CASE ("Accessibility: every control of settings, statistics and the lyrics editor has a name", "[gui][accessibility]")
{
    for (const auto* language : { "en", "el" })
    {
        ScopedLanguage scoped (language);
        PracticeFixture f;
        f.recordSessions();
        persist::SettingsStore store (f.root.child ("settings.json"));
        persist::LanguageSettings languageSettings (store, Localization::shared(), language);
        persist::AppearanceSettings appearance (store, [] (auto) {});
        hosting::AudioHost host (f.engine, manualDeviceTypes());
        gui::SettingsContext context { languageSettings, appearance, nullptr, nullptr, {}, {} };
        context.app = &f.app();
        context.audioHost = &host;
        {
            gui::SettingsComponent settings (context);
            settings.setSize (520, settings.preferredHeight());
            OnDesktop desktop (settings);
            INFO ("language " << language << ", settings");
            requireAllNamed (settings);
        }
        host.close();

        gui::StatisticsView statistics (f.app());
        statistics.setSize (900, 700);
        statistics.refresh();
        {
            OnDesktop desktop (statistics);
            INFO ("statistics");
            requireAllNamed (statistics);
        }

        gui::LyricsEditor editor (f.app(), *f.app().song (f.song.id));
        editor.setSize (640, 520);
        OnDesktop desktop (editor);
        INFO ("lyrics editor");
        requireAllNamed (editor);
    }
}

TEST_CASE ("Accessibility: every control of the sheets and the separation setup has a name", "[gui][accessibility]")
{
    for (const auto* language : { "en", "el" })
    {
        ScopedLanguage scoped (language);
        AppFixture f ([] (app::AppController::Options& options) {
            options.ytDlp = [] { return std::optional<std::vector<std::string>> ({ "yt-dlp" }); };
        });
        f.app().connectWorker();
        f.executor.drain();
        const auto song = f.addSong ("Setup Song");
        const auto separated = f.addSeparatedSong ({ StemKind::vocals, StemKind::instrumental }, "Separated");
        INFO ("language " << language);

        gui::SeparationSetup setup (f.app(), song.id);
        setup.setAdvancedOpen (true);
        setup.setSize (760, setup.layoutFor (760));
        {
            OnDesktop desktop (setup);
            INFO ("separation setup");
            requireAllNamed (setup);
        }
        gui::SongInfoDialog info (f.app(), *f.app().song (separated.id));
        info.setSize (460, 250);
        {
            OnDesktop desktop (info);
            INFO ("song info");
            requireAllNamed (info);
        }
        gui::WebImportDialog web (f.app());
        web.setSize (520, 300);
        {
            OnDesktop desktop (web);
            INFO ("web import");
            requireAllNamed (web);
        }
        FakeDialogs dialogs;
        gui::ExportMenu exportMenu (f.app(), dialogs, separated.id);
        exportMenu.setSize (120, 28);
        OnDesktop desktop (exportMenu);
        INFO ("export");
        requireAllNamed (exportMenu);
    }
}
