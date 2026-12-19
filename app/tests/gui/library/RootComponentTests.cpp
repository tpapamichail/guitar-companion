// RootComponent (Views/RootView.swift): columns, selection reactions, focus
// mode, statistics, sheets, alerts, drops; the web import sheet.
#include "GuiTestSupport.h"
#include "gc/gui/GcLookAndFeel.h"
#include "gc/gui/detail/DetailViews.h"
#include "gc/gui/library/RootComponent.h"

#include <catch2/catch_test_macros.hpp>

using namespace gc;
using namespace gc::test;

namespace
{
std::unique_ptr<juce::Component> named (const juce::String& name, int height)
{
    auto component = std::make_unique<juce::Component> (name);
    component->setSize (10, height);
    return component;
}
} // namespace

TEST_CASE ("The root shows sidebar, list and the empty library", "[gui][library]")
{
    AppFixture fixture;
    FakeDialogs dialogs;
    gui::RootComponent root (fixture.app(), dialogs);
    CHECK (root.getWidth() == gui::RootComponent::defaultWidth);
    CHECK (root.getHeight() == gui::RootComponent::defaultHeight);
    CHECK (root.sidebar().isVisible());
    CHECK (root.songList().isVisible());
    CHECK (root.sidebar().getRight() <= root.songList().getX());
    REQUIRE (root.detail() != nullptr);
    CHECK (dynamic_cast<gui::EmptyLibrary*> (root.detail()) != nullptr);
    CHECK (root.detail()->getX() >= root.songList().getRight());
    CHECK (root.transportBar() == nullptr);
}

TEST_CASE ("Selecting a song with stems loads it and leaves statistics", "[gui][library]")
{
    AppFixture fixture;
    const auto plain = fixture.addSong ("Plain");
    const auto separated = fixture.addSeparatedSong();
    FakeDialogs dialogs;
    gui::ViewSlots slots;
    slots.statistics = [] (app::AppController&) { return named ("statistics", 100); };
    slots.transportBar = [] (app::AppController&) { return named ("transport", 52); };
    gui::RootComponent root (fixture.app(), dialogs, slots);

    fixture.app().setSidebarSelection (app::SidebarItem::statistics());
    REQUIRE (root.detail() != nullptr);
    CHECK (root.detail()->getName() == "statistics");

    fixture.app().selectSong (plain.id);
    fixture.executor.drain();
    CHECK_FALSE (fixture.app().showStatistics());
    REQUIRE (root.songDetail() != nullptr);
    CHECK (root.songDetail()->songID() == plain.id);
    CHECK_FALSE (fixture.app().loadedSongID().has_value());
    CHECK (root.transportBar() == nullptr);

    fixture.app().selectSong (separated.id);
    fixture.executor.drain();
    CHECK (fixture.app().loadedSongID() == std::optional<Uuid> (separated.id));
    REQUIRE (root.songDetail() != nullptr);
    CHECK (root.songDetail()->songID() == separated.id);
    REQUIRE (root.transportBar() != nullptr);
    CHECK (root.transportBar()->getName() == "transport");
    CHECK (root.transportBar()->getBottom() == root.getHeight());
    CHECK (root.transportBar()->getX() == root.detail()->getX());
}

TEST_CASE ("Focus mode shows only the detail column and ends on a new selection", "[gui][library]")
{
    AppFixture fixture;
    const auto first = fixture.addSeparatedSong ({ StemKind::vocals, StemKind::instrumental }, "First");
    const auto second = fixture.addSeparatedSong ({ StemKind::vocals, StemKind::instrumental }, "Second");
    FakeDialogs dialogs;
    gui::RootComponent root (fixture.app(), dialogs);
    fixture.app().selectSong (first.id);
    fixture.executor.drain();

    fixture.app().setFocusMode (true);
    CHECK_FALSE (root.sidebar().isVisible());
    CHECK_FALSE (root.songList().isVisible());
    REQUIRE (root.detail() != nullptr);
    CHECK (root.detail()->getX() == 0);
    CHECK (root.detail()->getWidth() == root.getWidth());

    fixture.app().selectSong (second.id);
    fixture.executor.drain();
    CHECK_FALSE (fixture.app().focusMode());
    CHECK (root.sidebar().isVisible());
}

TEST_CASE ("The song info and web import sheets follow the controller", "[gui][library]")
{
    SharedLanguage english ("en");
    AppFixture fixture;
    const auto song = fixture.addSong ("Sheet Song");
    FakeDialogs dialogs;
    gui::RootComponent root (fixture.app(), dialogs);
    CHECK (root.sheet() == nullptr);

    fixture.app().setEditingInfoID (song.id);
    REQUIRE (root.sheet() != nullptr);
    CHECK (root.sheet()->getBounds() == root.getLocalBounds());
    CHECK (dynamic_cast<gui::SongInfoDialog*> (&root.sheet()->content()) != nullptr);

    fixture.app().setEditingInfoID (std::nullopt);
    CHECK (root.sheet() == nullptr);

    fixture.app().setURLImportPresented (true);
    REQUIRE (root.sheet() != nullptr);
    CHECK (dynamic_cast<gui::WebImportDialog*> (&root.sheet()->content()) != nullptr);
    fixture.app().setURLImportPresented (false);
    CHECK (root.sheet() == nullptr);
}

TEST_CASE ("Controller alerts become message boxes, with Show Log for worker failures", "[gui][library]")
{
    SharedLanguage english ("en");
    AppFixture fixture;
    FakeDialogs dialogs;
    gui::RootComponent root (fixture.app(), dialogs);
    juce::File revealed;
    fixture.app().onReveal = [&] (const juce::File& file) { revealed = file; };

    fixture.app().showAlert ({ "Separation failed", "boom", true });
    REQUIRE (dialogs.questions.size() == 1);
    CHECK (dialogs.questions[0].title == "Separation failed");
    CHECK (dialogs.questions[0].message == "boom");
    CHECK (dialogs.questions[0].buttons == juce::StringArray ({ "Show Log", "OK" }));
    dialogs.questions[0].done (0);
    CHECK_FALSE (fixture.app().alert().has_value());
    CHECK (revealed == fixture.app().workerLog());

    fixture.app().showAlert ({ "Plain", "message", false });
    REQUIRE (dialogs.questions.size() == 2);
    CHECK (dialogs.questions[1].buttons == juce::StringArray ({ "OK" }));
    dialogs.questions[1].done (0);
    CHECK_FALSE (fixture.app().alert().has_value());
}

TEST_CASE ("Dropped and chosen audio files are imported", "[gui][library]")
{
    AppFixture fixture;
    FakeDialogs dialogs;
    gui::RootComponent root (fixture.app(), dialogs);
    TempDir folder;
    const auto audio = folder.file().getChildFile ("dropped.wav");
    writeSignal (audio, 1, stemSignal (StemKind::other));

    CHECK (root.isInterestedInFileDrag ({ audio.getFullPathName() }));
    CHECK_FALSE (root.isInterestedInFileDrag ({ folder.file().getChildFile ("notes.txt").getFullPathName() }));
    root.filesDropped ({ audio.getFullPathName(), folder.file().getChildFile ("notes.txt").getFullPathName() }, 10, 10);
    fixture.executor.drain();
    REQUIRE (fixture.app().songs().size() == 1);
    CHECK (fixture.app().songs().front().title == "dropped");

    root.showImportChooser();
    REQUIRE (dialogs.audioRequests.size() == 1);
    dialogs.audioRequests.front() ({ audio });
    fixture.executor.drain();
    CHECK (fixture.app().songs().size() == 2);
}

TEST_CASE ("Asking for the guitar panel opens the guitar window once", "[gui][library]")
{
    AppFixture fixture;
    FakeDialogs dialogs;
    int opened = 0;
    gui::ViewSlots slots;
    slots.showGuitarWindow = [&] { ++opened; };
    gui::RootComponent root (fixture.app(), dialogs, slots);
    fixture.app().setShowGuitarPanel (true);
    CHECK (opened == 1);
    // The flag stays on: the studio runtime shows the window while it is set
    // (closing the window clears it). Other changes do not open it again.
    CHECK (fixture.app().showGuitarPanel());
    fixture.app().setFocusMode (true);
    CHECK (opened == 1);
    fixture.app().setShowGuitarPanel (false);
    fixture.app().setShowGuitarPanel (true);
    CHECK (opened == 2);
}

TEST_CASE ("The web import sheet needs the tools, the permission and a valid address", "[gui][library]")
{
    SharedLanguage english ("en");
    std::vector<std::pair<std::string, DownloadPermission>> downloads;
    AppFixture fixture ([&] (app::AppController::Options& options) {
        options.ffmpeg = [] { return std::optional<std::vector<std::string>> ({ "ffmpeg" }); };
        options.ytDlp = [] { return std::optional<std::vector<std::string>> ({ "yt-dlp" }); };
        options.webDownloader = [&] (const std::vector<std::string>&, const WebAddress& address, const juce::File&,
                                     DownloadPermission permission, const process::CancelToken&) -> URLDownloader::Download {
            downloads.emplace_back (address.text, permission);
            throw std::runtime_error ("offline");
        };
    });
    fixture.app().setURLImportPresented (true);
    gui::WebImportDialog dialog (fixture.app());
    auto* address = findChild<juce::TextEditor> (dialog, "web.address");
    auto* permission = findChild<juce::ToggleButton> (dialog, "web.permission");
    auto* import = findChild<juce::Button> (dialog, "web.import");
    REQUIRE (address != nullptr);
    REQUIRE (permission != nullptr);
    REQUIRE (import != nullptr);
    CHECK_FALSE (findChild<juce::Label> (dialog, "web.missingTools")->isVisible());

    CHECK_FALSE (import->isEnabled());
    type (*address, "https://example.com/song");
    CHECK_FALSE (import->isEnabled()); // permission not confirmed
    permission->setToggleState (true, juce::sendNotificationSync);
    CHECK (import->isEnabled());
    type (*address, "not a url");
    CHECK_FALSE (import->isEnabled());
    type (*address, "https://example.com/song");

    import->onClick();
    CHECK (fixture.app().urlImportInProgress());
    CHECK_FALSE (import->isEnabled());
    CHECK_FALSE (address->isEnabled());
    fixture.executor.drain();
    REQUIRE (downloads.size() == 1);
    CHECK (downloads[0].first == "https://example.com/song");
    CHECK (downloads[0].second == DownloadPermission::confirmedByUser);
    // The controller closes the sheet to show the failure.
    CHECK_FALSE (fixture.app().isURLImportPresented());
    CHECK (fixture.app().alert().has_value());

    fixture.app().setURLImportPresented (true);
    findChild<juce::Button> (dialog, "web.cancel")->onClick();
    CHECK_FALSE (fixture.app().isURLImportPresented());
}

TEST_CASE ("Without yt-dlp the web import sheet explains what to install", "[gui][library]")
{
    SharedLanguage english ("en");
    AppFixture fixture;
    gui::WebImportDialog dialog (fixture.app());
    auto* missing = findChild<juce::Label> (dialog, "web.missingTools");
    REQUIRE (missing != nullptr);
    CHECK (missing->isVisible());
    CHECK (missing->getText().contains ("yt-dlp"));
    CHECK_FALSE (findChild<juce::TextEditor> (dialog, "web.address")->isEnabled());
    CHECK_FALSE (findChild<juce::Button> (dialog, "web.permission")->isEnabled());
    CHECK_FALSE (dialog.canImport());
}

TEST_CASE ("Typed text follows a switch to the dark theme", "[gui][library][theme]")
{
    SharedLanguage english ("en");
    AppFixture fixture;
    const auto song = fixture.addSong ("Old Title");
    gui::GcLookAndFeel lookAndFeel;
    lookAndFeel.setPalette (gui::Palette::light());
    const auto dark = gui::Palette::dark();

    gui::SongInfoDialog info (fixture.app(), song);
    gui::WebImportDialog web (fixture.app());
    FakeDialogs dialogs;
    gui::SongList list (fixture.app(), dialogs);
    auto* title = findChild<juce::TextEditor> (info, "info.title");
    auto* address = findChild<juce::TextEditor> (web, "web.address");
    auto* search = findChild<juce::TextEditor> (list, "songs.search");
    REQUIRE (title != nullptr);
    REQUIRE (address != nullptr);
    REQUIRE (search != nullptr);
    info.setBounds (0, 0, 460, 260);
    web.setBounds (0, 0, 460, 260);
    list.setBounds (0, 0, 300, 400);
    for (auto* view : std::initializer_list<juce::Component*> { &info, &web, &list })
        view->setLookAndFeel (&lookAndFeel);
    type (*address, "WWWWWWWW");
    type (*search, "WWWWWWWW");
    type (*title, "WWWWWWWW");
    REQUIRE_FALSE (rendersColour (*title, dark.text));

    lookAndFeel.setPalette (dark);
    for (auto* view : std::initializer_list<juce::Component*> { &info, &web, &list })
        view->sendLookAndFeelChange();

    CHECK (rendersColour (*title, dark.text));
    CHECK (rendersColour (*address, dark.text));
    CHECK (rendersColour (*search, dark.text));
    for (auto* view : std::initializer_list<juce::Component*> { &info, &web, &list })
        view->setLookAndFeel (nullptr);
}

TEST_CASE ("The web import notes get all the lines they need", "[gui][library]")
{
    SharedLanguage greek ("el");
    AppFixture fixture;
    gui::WebImportDialog dialog (fixture.app());
    dialog.setSize (520, 300);
    for (const auto* id : { "web.missingTools", "web.caption" })
    {
        auto* label = findChild<juce::Label> (dialog, id);
        REQUIRE (label != nullptr);
        REQUIRE (label->isVisible());
        const auto font = label->getFont();
        const auto area = label->getBorderSize().subtractedFrom (label->getLocalBounds());
        juce::GlyphArrangement glyphs;
        glyphs.addJustifiedText (font, label->getText(), 0.0f, 0.0f, static_cast<float> (area.getWidth()),
                                 juce::Justification::left);
        const auto lines = juce::roundToInt (glyphs.getBoundingBox (0, -1, true).getHeight() / font.getHeight());
        INFO (id << " needs " << lines << " lines");
        CHECK (static_cast<int> (static_cast<float> (area.getHeight()) / font.getHeight()) >= lines);
    }
}

TEST_CASE ("The window title follows the shown song (Swift navigationTitle/Subtitle)", "[gui][library]")
{
    AppFixture fixture;
    const auto song = fixture.addSong ("Plain");
    FakeDialogs dialogs;
    gui::ViewSlots slots;
    juce::DocumentWindow window ("Guitar Companion", juce::Colours::black, 0, false);
    auto* root = new gui::RootComponent (fixture.app(), dialogs, slots);
    window.setContentOwned (root, false);
    CHECK (window.getName() == "Guitar Companion");

    fixture.app().selectSong (song.id);
    fixture.executor.drain();
    const auto artist = juce::String::fromUTF8 (song.artist.c_str());
    CHECK (window.getName() == "Plain" + juce::String::fromUTF8 (" — ") + artist);

    fixture.app().setSidebarSelection (app::SidebarItem::statistics());
    CHECK (window.getName() == "Guitar Companion");
}

TEST_CASE ("The window opens at the Swift app's default size with a unified toolbar row", "[gui][library][shell]")
{
    SharedLanguage english ("en");
    AppFixture fixture;
    FakeDialogs dialogs;
    gui::RootComponent root (fixture.app(), dialogs);
    // WindowGroup.defaultSize(width: 1320, height: 820).
    CHECK (gui::RootComponent::defaultWidth == 1320);
    CHECK (gui::RootComponent::defaultHeight == 820);
    CHECK (gui::RootComponent::toolbarHeight == 52);
    // NavigationSplitView ideal column widths.
    CHECK (root.sidebar().getWidth() == 200);
    CHECK (root.songList().getWidth() == 300);
    // Sidebar and list run under the toolbar band; the detail starts below it.
    CHECK (root.sidebar().getY() == 0);
    CHECK (root.songList().getY() == 0);
    REQUIRE (root.detail() != nullptr);
    CHECK (root.detail()->getY() == gui::RootComponent::toolbarHeight);

    // Toolbar items: the sidebar toggle over the sidebar, the guitar button at
    // the start of the detail's toolbar.
    auto* toggle = findChild<juce::Button> (root, "toolbar.sidebar");
    auto* guitar = findChild<juce::Button> (root, "toolbar.guitar");
    REQUIRE (toggle != nullptr);
    REQUIRE (guitar != nullptr);
    CHECK (toggle->getBounds().getBottom() <= gui::RootComponent::toolbarHeight);
    CHECK (toggle->getRight() <= root.sidebar().getRight());
    CHECK (guitar->getBounds().getBottom() <= gui::RootComponent::toolbarHeight);
    CHECK (guitar->getX() >= root.songList().getRight());
    CHECK (guitar->getX() < root.songList().getRight() + 40);
    CHECK (guitar->getTooltip() == "Guitar input, tuner and effects");

    guitar->onClick();
    CHECK (fixture.app().showGuitarPanel());
}

TEST_CASE ("The sidebar toggle collapses and restores the sidebar", "[gui][library][shell]")
{
    AppFixture fixture;
    FakeDialogs dialogs;
    gui::RootComponent root (fixture.app(), dialogs);
    auto* toggle = findChild<juce::Button> (root, "toolbar.sidebar");
    REQUIRE (toggle != nullptr);

    toggle->onClick();
    CHECK_FALSE (root.sidebar().isVisible());
    CHECK (root.songList().getX() == 0);
    // The toggle stays put; the list's toolbar title moves clear of it.
    CHECK (toggle->isVisible());
    CHECK (root.songList().headerLeadingInset() >= toggle->getRight());

    toggle->onClick();
    CHECK (root.sidebar().isVisible());
    CHECK (root.songList().getX() == root.sidebar().getRight());
    CHECK (root.songList().headerLeadingInset() == 0);
}

TEST_CASE ("The song list's toolbar shows the app title and the sort menu", "[gui][library][shell]")
{
    SharedLanguage english ("en");
    AppFixture fixture;
    FakeDialogs dialogs;
    gui::SongList list (fixture.app(), dialogs);
    list.setSize (300, 700);
    CHECK (list.headerTitle() == "Guitar Companion");
    const auto sort = list.sortButton().getBounds();
    CHECK (sort.getBottom() <= gui::RootComponent::toolbarHeight);
    CHECK (sort.getRight() <= list.getWidth() - 8);
    // The search field sits under the toolbar, the rows below it.
    CHECK (list.searchField().getY() >= gui::RootComponent::toolbarHeight);
    CHECK (list.listBox().getY() >= list.searchField().getBottom());
    CHECK (gui::SongList::rowHeight == 52);
}

TEST_CASE ("Sidebar rows sit below the toolbar band at the macOS row height", "[gui][library][shell]")
{
    AppFixture fixture;
    gui::Sidebar sidebar (fixture.app());
    sidebar.setSize (200, 820);
    auto* allSongs = findChild<juce::Button> (sidebar, "sidebar.allSongs");
    auto* favorites = findChild<juce::Button> (sidebar, "sidebar.favorites");
    REQUIRE (allSongs != nullptr);
    REQUIRE (favorites != nullptr);
    const auto top = allSongs->getScreenY() - sidebar.getScreenY();
    CHECK (top >= gui::RootComponent::toolbarHeight);
    CHECK (allSongs->getHeight() == 28);
    CHECK (favorites->getY() - allSongs->getY() == 28);
    auto* import = findChild<juce::Button> (sidebar, "sidebar.import");
    REQUIRE (import != nullptr);
    CHECK (import->getHeight() == 28); // .controlSize(.large)
}
