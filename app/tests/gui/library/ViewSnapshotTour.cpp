// Review snapshots of the library and detail views in every state, light and
// dark, English and Greek. Hidden ([.]): run on demand with
//   GC_SNAPSHOT_DIR=<dir> gc_tests "[snapshot-tour]"
#include "GuiTestSupport.h"
#include "gc/gui/GcLookAndFeel.h"
#include "gc/gui/Snapshot.h"
#include "gc/gui/detail/DetailViews.h"
#include "gc/gui/library/RootComponent.h"

#include <catch2/catch_test_macros.hpp>

using namespace gc;
using namespace gc::test;

namespace
{
gui::ThemeController* tourTheme = nullptr;

void shoot (juce::Component& view, int width, int height, const juce::String& name)
{
    auto& theme = *tourTheme;
    const juce::File directory (juce::SystemStats::getEnvironmentVariable ("GC_SNAPSHOT_DIR", {}));
    view.setLookAndFeel (&theme.lookAndFeel());
    view.setSize (width, height);
    const auto files = gui::writeThemedSnapshots (view, theme, directory,
                                                  name + "-" + Localization::shared().language());
    view.setLookAndFeel (nullptr);
    CHECK (files.size() == 2);
}
} // namespace

TEST_CASE ("Snapshot tour of the library and detail views", "[.][snapshot-tour]")
{
    REQUIRE (juce::SystemStats::getEnvironmentVariable ("GC_SNAPSHOT_DIR", {}).isNotEmpty());
    gui::ThemeController theme ([] { return false; }, false);
    tourTheme = &theme;
    for (const auto* language : { "en", "el" })
    {
        SharedLanguage shared (language);
        {
            AppFixture fixture;
            FakeDialogs dialogs;
            gui::RootComponent root (fixture.app(), dialogs);
            shoot (root, 1100, 720, "root-empty");
        }
        {
            AppFixture fixture;
            fixture.worker->catalog[1].id = "hold-max";
            fixture.app().connectWorker();
            fixture.executor.drain();
            auto favourite = fixture.addSeparatedSong ({ StemKind::vocals, StemKind::instrumental }, "Funk Practice");
            fixture.app().toggleFavorite (favourite);
            fixture.executor.drain();
            const auto busy = fixture.addSong ("Busy Song");
            fixture.addSong ("Blues in A");
            FakeDialogs dialogs;
            gui::RootComponent root (fixture.app(), dialogs);
            fixture.app().selectSong (busy.id);
            fixture.executor.drain();
            shoot (root, 1100, 720, "root-setup");

            fixture.app().selectSong (favourite.id);
            fixture.app().loadPlayer (*fixture.app().song (favourite.id));
            fixture.executor.drain();
            shoot (root, 1100, 720, "root-loaded");

            // The held separation never finishes: no draining after this.
            fixture.app().chooseGoal (PracticeGoal::backing);
            fixture.app().startSeparation (*fixture.app().song (busy.id));
            fixture.app().selectSong (busy.id);
            shoot (root, 1100, 720, "root-separating");

            type (root.songList().searchField(), "zzz");
            shoot (root, 1100, 720, "root-no-matches");
            type (root.songList().searchField(), {});

            gui::SeparationProgress progress (fixture.app());
            shoot (progress, 760, gui::SeparationProgress::preferredHeight, "progress");

            gui::SongInfoDialog info (fixture.app(), *fixture.app().song (favourite.id));
            shoot (info, 460, 250, "song-info");
            fixture.app().cancelSeparation();
            fixture.executor.drain();
        }
        {
            AppFixture fixture;
            fixture.app().connectWorker();
            fixture.executor.drain();
            fixture.app().setMode (SeparationMode::vocals);
            const auto song = fixture.addSong ("Advanced");
            gui::SeparationSetup setup (fixture.app(), song.id);
            setup.setAdvancedOpen (true);
            shoot (setup, 760, setup.layoutFor (760), "setup-advanced");
        }
        {
            AppFixture fixture ([] (auto&) {}, false);
            const auto song = fixture.addSong ("No Worker");
            gui::SeparationSetup setup (fixture.app(), song.id);
            shoot (setup, 760, setup.layoutFor (760), "setup-not-ready");
            gui::WebImportDialog web (fixture.app());
            shoot (web, 520, 300, "web-import-missing-tools");
        }
        {
            AppFixture fixture ([] (app::AppController::Options& options) {
                options.ytDlp = [] { return std::optional<std::vector<std::string>> ({ "yt-dlp" }); };
            });
            gui::WebImportDialog web (fixture.app());
            shoot (web, 520, 300, "web-import");
        }
    }
}
