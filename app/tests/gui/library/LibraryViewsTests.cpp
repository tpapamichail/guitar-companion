// Sidebar, worker status, song list and rows (Views/RootView.swift), driven
// through a real AppController with the fake worker and manual executor.
#include "GuiTestSupport.h"
#include "gc/gui/library/LibraryViews.h"

#include <catch2/catch_test_macros.hpp>

using namespace gc;
using namespace gc::test;

namespace
{
Song addSongBy (AppFixture& fixture, const std::string& title, const std::string& artist, bool favorite = false)
{
    auto song = fixture.addSong (title);
    song.artist = artist;
    song.isFavorite = favorite;
    fixture.app().save (song);
    fixture.executor.drain();
    return song;
}

juce::Button* button (juce::Component& parent, const juce::String& id) { return findChild<juce::Button> (parent, id); }
} // namespace

TEST_CASE ("The worker badge shows the engine state and retries", "[gui][library]")
{
    SharedLanguage english ("en");
    AppFixture ready;
    gui::WorkerStatusBadge badge (ready.app());
    CHECK (badge.text() == juce::String::fromUTF8 ("AI engine ready · CPU"));
    CHECK (button (badge, "worker.retry")->isVisible() == false);

    AppFixture failing ([] (auto&) {}, true);
    failing.worker->helloError = worker::WorkerClientError::worker ("startup", "no python");
    failing.app().connectWorker();
    failing.executor.drain();
    gui::WorkerStatusBadge broken (failing.app());
    CHECK (broken.text() == "AI engine unavailable");
    auto* retry = button (broken, "worker.retry");
    REQUIRE (retry != nullptr);
    CHECK (retry->isVisible());
    CHECK (retry->getTooltip().isNotEmpty());

    failing.worker->helloError.reset();
    const auto calls = failing.worker->helloCalls;
    retry->onClick();
    CHECK (broken.text() == juce::String::fromUTF8 ("AI engine starting…"));
    failing.executor.drain();
    CHECK (failing.worker->helloCalls == calls + 1);
    CHECK (broken.text() == juce::String::fromUTF8 ("AI engine ready · CPU"));
}

TEST_CASE ("The sidebar selects sections, statistics and artists", "[gui][library]")
{
    SharedLanguage english ("en");
    AppFixture fixture;
    addSongBy (fixture, "One", "Zeta");
    addSongBy (fixture, "Two", "alpha");
    addSongBy (fixture, "Three", "Alpha");

    gui::Sidebar sidebar (fixture.app());
    sidebar.setSize (210, 700);
    CHECK (sidebar.artistNames() == juce::StringArray ({ "alpha", "Zeta" }));
    CHECK (button (sidebar, "sidebar.allSongs")->getToggleState());

    button (sidebar, "sidebar.favorites")->onClick();
    CHECK (fixture.app().query().section == LibrarySection::favorites);
    CHECK (button (sidebar, "sidebar.favorites")->getToggleState());
    CHECK_FALSE (button (sidebar, "sidebar.allSongs")->getToggleState());

    auto* artist = button (sidebar, "sidebar.artist.1");
    REQUIRE (artist != nullptr);
    CHECK (artist->getButtonText() == "Zeta");
    artist->onClick();
    CHECK (fixture.app().query().artist == std::optional<std::string> ("Zeta"));
    CHECK (fixture.app().visibleSongs().size() == 1);
    CHECK (artist->getToggleState());

    button (sidebar, "sidebar.statistics")->onClick();
    CHECK (fixture.app().showStatistics());
    CHECK (button (sidebar, "sidebar.statistics")->getToggleState());
    CHECK_FALSE (artist->getToggleState());

    // A new artist appears without rebuilding the sidebar by hand.
    addSongBy (fixture, "Four", "Beta");
    CHECK (sidebar.artistNames() == juce::StringArray ({ "alpha", "Beta", "Zeta" }));
}

TEST_CASE ("The sidebar import buttons call back and relabel in Greek", "[gui][library]")
{
    AppFixture fixture;
    gui::Sidebar sidebar (fixture.app());
    sidebar.setSize (210, 700);
    int imports = 0, web = 0;
    sidebar.onImportAudio = [&] { ++imports; };
    sidebar.onImportFromWeb = [&] { ++web; };
    button (sidebar, "sidebar.import")->onClick();
    button (sidebar, "sidebar.web")->onClick();
    CHECK (imports == 1);
    CHECK (web == 1);

    SharedLanguage greek ("el");
    CHECK (button (sidebar, "sidebar.allSongs")->getButtonText() == utf8 ("Όλα τα τραγούδια"));
    CHECK (button (sidebar, "sidebar.import")->getButtonText() == utf8 ("Εισαγωγή ήχου…"));
}

TEST_CASE ("A song row shows artist, duration, favourite, stems and separation progress", "[gui][library]")
{
    SharedLanguage english ("en");
    AppFixture fixture ([] (auto& options) { juce::ignoreUnused (options); });
    fixture.worker->catalog[1].id = "hold-vocals";
    fixture.app().connectWorker();
    fixture.executor.drain();
    auto plain = fixture.addSong ("Plain", 125);
    plain.artist = "";
    plain.isFavorite = true;
    fixture.app().save (plain);
    auto separated = fixture.addSeparatedSong ({ StemKind::vocals, StemKind::drums, StemKind::bass });

    const auto row = gui::songRowInfo (fixture.app(), *fixture.app().song (plain.id));
    CHECK (row.title == "Plain");
    CHECK (row.subtitle == "Unknown Artist");
    CHECK (row.duration == "2:05");
    CHECK (row.favorite);
    CHECK (row.stemCount == 0);
    CHECK (row.progress == gui::SongRowInfo::Progress::none);

    const auto stems = gui::songRowInfo (fixture.app(), separated);
    CHECK (stems.subtitle == "Synthetic Band");
    CHECK (stems.stemCount == 3);
    CHECK (stems.stemTooltip == juce::String::fromUTF8 ("Vocals · Drums · Bass"));

    fixture.app().chooseGoal (PracticeGoal::backing);
    fixture.app().startSeparation (*fixture.app().song (plain.id));
    const auto running = gui::songRowInfo (fixture.app(), *fixture.app().song (plain.id));
    CHECK (running.progress == gui::SongRowInfo::Progress::indeterminate);
    CHECK (running.stemCount == 0);
    fixture.app().cancelSeparation();
    fixture.executor.drain();
}

TEST_CASE ("The song list filters by search and sorts from its menu", "[gui][library]")
{
    SharedLanguage english ("en");
    AppFixture fixture;
    addSongBy (fixture, "Bravo", "Band B");
    addSongBy (fixture, "Alpha", "Band A");
    FakeDialogs dialogs;
    gui::SongList list (fixture.app(), dialogs);
    list.setSize (300, 600);
    REQUIRE (list.rows().size() == 2);

    list.applySort (1 + static_cast<int> (LibrarySort::title));
    CHECK (fixture.app().query().sort == LibrarySort::title);
    CHECK (list.rows().front().title == "Alpha");
    // The menu ticks the current sort.
    const auto sortMenu = list.sortMenu();
    juce::PopupMenu::MenuItemIterator items (sortMenu);
    int ticked = 0;
    while (items.next())
        if (items.getItem().isTicked)
            ticked = items.getItem().itemID;
    CHECK (ticked == 1 + static_cast<int> (LibrarySort::title));

    type (list.searchField(), "brav");
    CHECK (fixture.app().query().search == "brav");
    REQUIRE (list.rows().size() == 1);
    CHECK (list.rows().front().title == "Bravo");

    type (list.searchField(), "nothing like it");
    CHECK (list.rows().empty());
    CHECK (list.emptyTitle() == "No matches");
    auto* clear = findChild<juce::Button> (list, "songs.clearFilters");
    REQUIRE (clear != nullptr);
    CHECK (clear->isVisible());
    clear->onClick();
    CHECK (list.rows().size() == 2);
    CHECK (list.searchField().getText().isEmpty());
    CHECK (list.emptyTitle().isEmpty());
}

TEST_CASE ("An empty library says how to add songs", "[gui][library]")
{
    SharedLanguage english ("en");
    AppFixture fixture;
    FakeDialogs dialogs;
    gui::SongList list (fixture.app(), dialogs);
    CHECK (list.emptyTitle() == "No Songs");
}

TEST_CASE ("The sort control stays within the song list column", "[gui][library]")
{
    AppFixture fixture;
    FakeDialogs dialogs;
    gui::SongList list (fixture.app(), dialogs);
    for (int width : { 260, 300, 420 })
    {
        list.setSize (width, 500);
        const auto sort = list.sortButton().getBounds();
        CHECK_FALSE (sort.isEmpty());
        CHECK (list.searchField().getWidth() > 100);
        CHECK (list.getLocalBounds().contains (sort));
        CHECK_FALSE (list.searchField().getBounds().intersects (sort));
    }
}

TEST_CASE ("Clicking a row selects the song; blank space below keeps the selection", "[gui][library]")
{
    AppFixture fixture;
    const auto first = fixture.addSong ("First");
    const auto second = fixture.addSong ("Second");
    FakeDialogs dialogs;
    gui::SongList list (fixture.app(), dialogs);
    list.setSize (300, 600);
    auto& box = list.listBox();

    const auto rowOf = [&] (const Uuid& id) {
        for (size_t i = 0; i < list.rows().size(); ++i)
            if (list.rows()[i].id == id)
                return static_cast<int> (i);
        return -1;
    };

    box.selectRow (rowOf (second.id));
    CHECK (fixture.app().selectedSongID() == std::optional<Uuid> (second.id));

    // The empty area below the two rows.
    const auto blank = juce::Point<float> (100.0f, static_cast<float> (2 * gui::SongList::rowHeight + 24));
    REQUIRE (box.getRowContainingPosition (100, 2 * gui::SongList::rowHeight + 24) == -1);
    click (box, blank);
    CHECK (fixture.app().selectedSongID() == std::optional<Uuid> (second.id));
    CHECK (box.getSelectedRow() == rowOf (second.id));

    // A deselect from the list (e.g. a cmd-click on the selected row) is undone.
    box.deselectAllRows();
    CHECK (fixture.app().selectedSongID() == std::optional<Uuid> (second.id));
    CHECK (box.getSelectedRow() == rowOf (second.id));

    // The controller's selection shows in the list.
    fixture.app().selectSong (first.id);
    CHECK (box.getSelectedRow() == rowOf (first.id));
}

TEST_CASE ("The row menu edits, favours, deletes stems and asks before removing", "[gui][library]")
{
    SharedLanguage english ("en");
    AppFixture fixture;
    auto song = fixture.addSeparatedSong();
    FakeDialogs dialogs;

    const auto menu = gui::songContextMenu (fixture.app(), song);
    juce::PopupMenu::MenuItemIterator items (menu);
    juce::StringArray names;
    while (items.next())
        if (! items.getItem().isSeparator)
            names.add (items.getItem().text);
    CHECK (names == strings ({ juce::String::fromUTF8 ("Edit Info…"), "Add to Favorites",
                                         "Delete Generated Stems", juce::String::fromUTF8 ("Remove from Library…") }));

    gui::performSongMenuItem (fixture.app(), dialogs, song, gui::songMenuEditInfo);
    CHECK (fixture.app().editingInfoID() == std::optional<Uuid> (song.id));

    gui::performSongMenuItem (fixture.app(), dialogs, song, gui::songMenuToggleFavorite);
    fixture.executor.drain();
    CHECK (fixture.app().song (song.id)->isFavorite);

    gui::performSongMenuItem (fixture.app(), dialogs, *fixture.app().song (song.id), gui::songMenuDeleteStems);
    fixture.executor.drain();
    CHECK_FALSE (fixture.app().song (song.id)->hasStems());

    fixture.app().selectSong (song.id);
    gui::performSongMenuItem (fixture.app(), dialogs, *fixture.app().song (song.id), gui::songMenuRemove);
    REQUIRE (dialogs.questions.size() == 1);
    const auto& question = dialogs.questions.front();
    CHECK (question.title == "Remove this song from the library?");
    CHECK (question.message == "The library copy and generated stems are deleted. Your original audio file is not touched.");
    CHECK (question.buttons == juce::StringArray ({ "Remove", "Cancel" }));
    question.done (1); // Cancel
    CHECK (fixture.app().song (song.id).has_value());
    dialogs.questions.front().done (0);
    fixture.executor.drain();
    CHECK_FALSE (fixture.app().song (song.id).has_value());
    // Deleting the selected song clears the selection.
    CHECK_FALSE (fixture.app().selectedSongID().has_value());
}

TEST_CASE ("Removing a song with takes offers to save them first", "[gui][library]")
{
    SharedLanguage english ("en");
    AppFixture fixture;
    auto song = fixture.addSong ("With Takes");
    Take take;
    take.id = Uuid::random();
    take.name = "Take 1";
    take.fileName = "takes/take-1.wav";
    take.end = 1;
    song.takes.push_back (take);
    writeSignal (fixture.paths.songDirectory (song.id).getChildFile ("takes/take-1.wav"), 1, stemSignal (StemKind::guitar));
    fixture.app().save (song);
    fixture.executor.drain();
    FakeDialogs dialogs;

    gui::confirmRemoval (fixture.app(), dialogs, song);
    REQUIRE (dialogs.questions.size() == 1);
    const auto& question = dialogs.questions.front();
    CHECK (question.message.contains (juce::String::fromUTF8 ("“With Takes”")));
    CHECK (question.message.contains ("(1)"));
    CHECK (question.buttons
           == strings ({ juce::String::fromUTF8 ("Save Takes and Remove…"), "Delete Song and Takes", "Cancel" }));

    question.done (0);
    REQUIRE (dialogs.folderRequests.size() == 1);
    CHECK (dialogs.folderRequests.front().first == "Save Takes and Remove");
    TempDir backup;
    dialogs.folderRequests.front().second (backup.file());
    fixture.executor.drain();
    CHECK_FALSE (fixture.app().song (song.id).has_value());
    CHECK (backup.file().getNumberOfChildFiles (juce::File::findDirectories) == 1);
}

TEST_CASE ("Only audio files are importable from a drop", "[gui][library]")
{
    const auto files = gui::importableFiles ({ "/a/song.MP3", "/a/notes.txt", "/a/take.wav", "/a/folder" });
    REQUIRE (files.size() == 2);
    CHECK (files[0].getFileName() == "song.MP3");
    CHECK (files[1].getFileName() == "take.wav");
}
