// Song detail column (Views/SongDetailView.swift): header, separation setup
// and progress, the engine choice, export menu and song info sheet.
#include "../library/GuiTestSupport.h"
#include "gc/gui/DisplayNames.h"
#include "gc/gui/Typography.h"
#include "gc/gui/detail/DetailViews.h"
#include "gc/gui/practice/PracticeWidgets.h"
#include "gc/gui/focus/FocusMode.h"

#include <catch2/catch_test_macros.hpp>

using namespace gc;
using namespace gc::test;

namespace
{
juce::StringArray itemNames (const juce::PopupMenu& menu)
{
    juce::StringArray names;
    juce::PopupMenu::MenuItemIterator items (menu);
    while (items.next())
        if (! items.getItem().isSeparator)
            names.add (items.getItem().text);
    return names;
}

const juce::PopupMenu::Item* findItem (const juce::PopupMenu& menu, const juce::String& text)
{
    juce::PopupMenu::MenuItemIterator items (menu, true);
    while (items.next())
        if (items.getItem().text == text)
            return &items.getItem();
    return nullptr;
}

const juce::PopupMenu::Item* findItem (const juce::PopupMenu& menu, int id)
{
    juce::PopupMenu::MenuItemIterator items (menu, true);
    while (items.next())
        if (items.getItem().itemID == id)
            return &items.getItem();
    return nullptr;
}

std::unique_ptr<juce::Component> slotComponent (const juce::String& name, int height)
{
    auto component = std::make_unique<juce::Component> (name);
    component->setSize (10, height);
    return component;
}
} // namespace

TEST_CASE ("Model notes say installed or how much the first use downloads", "[gui][detail]")
{
    SharedLanguage english ("en");
    auto model = catalogModel ("m", SeparationMode::vocals, { StemKind::vocals }, { QualityTier::max }, true, 120);
    CHECK (gui::modelNote (model) == "Installed");
    model.isInstalled = false;
    CHECK (gui::modelNote (model) == "Downloads about 120 MB on first use, then works offline");
    model.requiresConversion = true;
    CHECK (gui::modelNote (model) == "First use downloads about 120 MB and converts it for the GPU once, then works offline");
}

TEST_CASE ("Progress texts show stage, download percent, elapsed time and a reliable estimate", "[gui][detail]")
{
    SharedLanguage english ("en");
    app::SeparationJobState job;
    job.modelName = "Model";
    auto text = gui::separationProgressText (job, 65, "mps");
    CHECK (text.stage == juce::String::fromUTF8 ("Loading model…"));
    CHECK (text.elapsed == "Elapsed 1:05");
    CHECK (text.download.isEmpty());
    CHECK (text.remaining.isEmpty());

    job.stage = worker::SeparationStage::downloadingModel;
    job.fraction = 0.42;
    text = gui::separationProgressText (job, 10, "mps");
    CHECK (text.download == "42%");
    job.fraction = 1.0;
    CHECK (gui::separationProgressText (job, 10, "mps").download
           == juce::String::fromUTF8 ("· preparing for the GPU (first use only)…"));

    job.stage = worker::SeparationStage::separating;
    job.fraction = 0.1;
    CHECK (gui::separationProgressText (job, 30, "mps").remaining.isEmpty()); // < 15 %: no estimate yet
    job.fraction = 0.5;
    text = gui::separationProgressText (job, 30, "mps");
    CHECK (text.stage == juce::String::fromUTF8 ("Separating stems on the GPU…"));
    CHECK (text.remaining == juce::String::fromUTF8 ("· about 0:30 left"));
    CHECK (gui::separationProgressText (job, 30, "cpu").stage == juce::String::fromUTF8 ("Separating stems on the CPU…"));
}

TEST_CASE ("The setup offers the available goals and separates the chosen model", "[gui][detail]")
{
    SharedLanguage english ("en");
    AppFixture fixture;
    const auto song = fixture.addSong ("Setup");
    gui::SeparationSetup setup (fixture.app(), song.id);
    setup.layoutFor (800);

    // band4 is not in the fake catalog: "Play with drums and bass" is unavailable.
    auto* rhythm = findChild<juce::Button> (setup, "setup.goal.rhythm");
    auto* backing = findChild<juce::Button> (setup, "setup.goal.backing");
    REQUIRE (rhythm != nullptr);
    REQUIRE (backing != nullptr);
    CHECK_FALSE (rhythm->isEnabled());
    CHECK (backing->isEnabled());

    backing->onClick();
    CHECK (fixture.app().practiceGoal() == std::optional<PracticeGoal> (PracticeGoal::backing));
    CHECK (backing->getToggleState());
    CHECK (findChild<juce::Label> (setup, "setup.preset")->getText() == gui::displayName (PracticePreset::withoutVocals));

    auto* separate = findChild<juce::Button> (setup, "setup.separate");
    REQUIRE (separate != nullptr);
    // Swift: Label ("Separate", systemImage: "wand.and.stars"), .borderedProminent;
    // the DisclosureGroup's chevron before "Advanced settings".
    auto* separateIcon = dynamic_cast<gui::practice::IconButton*> (separate);
    REQUIRE (separateIcon != nullptr);
    CHECK (separateIcon->text() == "Separate");
    CHECK (separateIcon->tintId() == gui::onAccentTextColourId);
    auto* advanced = dynamic_cast<gui::practice::IconButton*> (findChild<juce::Button> (setup, "setup.advanced"));
    REQUIRE (advanced != nullptr);
    CHECK (advanced->text() == "Advanced settings");
    CHECK (setup.canSeparate());
    CHECK (separate->isEnabled());
    CHECK (setup.blockedReason().isEmpty());
    separate->onClick();
    CHECK (fixture.app().job().has_value());
    CHECK (setup.blockedReason() == "Another song is being separated.");
    CHECK_FALSE (separate->isEnabled());
    fixture.executor.drain();
    CHECK (fixture.app().song (song.id)->hasStems());
}

TEST_CASE ("Advanced settings choose stems and quality and explain unavailable models", "[gui][detail]")
{
    SharedLanguage english ("en");
    AppFixture fixture ([] (auto&) {});
    auto unavailable = catalogModel ("band4-x", SeparationMode::band4, { StemKind::drums }, { QualityTier::max });
    unavailable.isAvailable = false;
    unavailable.displayName = "Converter Model";
    fixture.worker->catalog.push_back (unavailable);
    fixture.app().connectWorker();
    fixture.executor.drain();
    fixture.app().setMode (SeparationMode::vocals); // connecting chose the first goal (band6)
    const auto song = fixture.addSong ("Advanced");
    gui::SeparationSetup setup (fixture.app(), song.id);
    const auto closedHeight = setup.layoutFor (800);
    CHECK_FALSE (setup.isAdvancedOpen());
    auto* mode = findChild<juce::ComboBox> (setup, "setup.mode");
    REQUIRE (mode != nullptr);
    CHECK_FALSE (mode->isVisible());

    findChild<juce::Button> (setup, "setup.advanced")->onClick();
    CHECK (setup.isAdvancedOpen());
    CHECK (setup.layoutFor (800) > closedHeight);
    CHECK (setup.getHeight() == setup.layoutFor (800));
    CHECK (mode->isVisible());
    CHECK (mode->getNumItems() == 2); // vocals, band6
    CHECK (mode->getItemText (0) == gui::displayName (SeparationMode::vocals));

    // Vocals offers balanced and max: a segmented quality choice.
    auto* balanced = findChild<juce::Button> (setup, "setup.quality.balanced");
    REQUIRE (balanced != nullptr);
    CHECK (balanced->isVisible());
    balanced->onClick();
    CHECK (fixture.app().quality() == QualityTier::balanced);
    CHECK (findChild<juce::Label> (setup, "setup.model")->getText() == "Model vocals-balanced");

    mode->setSelectedItemIndex (1, juce::sendNotificationSync);
    CHECK (fixture.app().mode() == SeparationMode::band6);
    CHECK_FALSE (findChild<juce::Button> (setup, "setup.quality.balanced")->isVisible()); // only one tier

    bool explained = false;
    for (auto* child : setup.getChildren())
        if (auto* label = dynamic_cast<juce::Label*> (child))
            explained |= label->isVisible() && label->getText().startsWith ("Converter Model needs the model converter");
    CHECK (explained);
}

TEST_CASE ("The engine choice switches the worker to the CPU", "[gui][detail]")
{
    SharedLanguage english ("en");
    AppFixture fixture;
    gui::EngineChoice engine (fixture.app());
    auto& device = engine.deviceBox();
    auto& backend = engine.backendBox();
    CHECK (device.getSelectedItemIndex() == 0);
    CHECK (device.getItemText (1) == "CPU");
    CHECK (backend.getItemText (0) == "Automatic");

    const auto factoryCalls = fixture.factoryCalls.size();
    device.setSelectedItemIndex (1, juce::sendNotificationSync);
    CHECK (fixture.app().workerOptions().device == worker::WorkerDevice::cpu);
    CHECK (fixture.factoryCalls.size() == factoryCalls + 1);
    CHECK (fixture.factoryCalls.back().device == worker::WorkerDevice::cpu);
    fixture.executor.drain();

    backend.setSelectedId (1 + static_cast<int> (worker::WorkerBackend::torch), juce::sendNotificationSync);
    CHECK (fixture.app().workerOptions().backend == worker::WorkerBackend::torch);
    CHECK (fixture.app().workerOptions().device == worker::WorkerDevice::cpu);
}

TEST_CASE ("Without a ready worker the setup shows the status and the engine choice", "[gui][detail]")
{
    SharedLanguage english ("en");
    AppFixture fixture ([] (auto&) {}, false);
    const auto song = fixture.addSong ("No Worker");
    gui::SeparationSetup setup (fixture.app(), song.id);
    setup.layoutFor (800);
    CHECK_FALSE (findChild<juce::Button> (setup, "setup.goal.backing")->isVisible());
    CHECK_FALSE (findChild<juce::Button> (setup, "setup.separate")->isVisible());
    CHECK (findChild<juce::ComboBox> (setup, "engine.device")->isVisible());
    CHECK (findChild<gui::WorkerStatusBadge> (setup, "setup.status")->isVisible());
    CHECK (findChild<juce::Label> (setup, "setup.privacy")->getText()
           == "Extract the original recorded parts locally on your computer. Nothing is uploaded.");
}

TEST_CASE ("Separate Again shows the setup with a Cancel button", "[gui][detail]")
{
    SharedLanguage english ("en");
    AppFixture fixture;
    const auto song = fixture.addSeparatedSong();
    int cancelled = 0;
    gui::SeparationSetup setup (fixture.app(), song.id, [&] { ++cancelled; });
    setup.layoutFor (800);
    auto* cancel = findChild<juce::Button> (setup, "setup.cancel");
    REQUIRE (cancel != nullptr);
    CHECK (cancel->isVisible());
    cancel->onClick();
    CHECK (cancelled == 1);
}

TEST_CASE ("The progress view tracks the job and cancels it", "[gui][detail]")
{
    SharedLanguage english ("en");
    AppFixture fixture;
    fixture.worker->catalog[1].id = "hold-max";
    fixture.app().connectWorker();
    fixture.executor.drain();
    const auto song = fixture.addSong ("Busy");
    fixture.app().chooseGoal (PracticeGoal::backing);
    fixture.app().startSeparation (song);
    REQUIRE (fixture.app().job().has_value());

    gui::SeparationProgress progress (fixture.app());
    CHECK (progress.stageText().isNotEmpty());
    auto* cancel = findChild<juce::Button> (progress, "progress.cancel");
    REQUIRE (cancel != nullptr);
    // SeparationProgressView: a regular-size bordered Cancel (22 pt, as wide as its label
    // plus the bezel), under a 6 pt linear progress bar, with 14 pt between the rows.
    CHECK (cancel->getHeight() == 22);
    CHECK (cancel->getBottom() <= progress.getHeight() - 16);
    const auto label = juce::GlyphArrangement::getStringWidthInt (gui::Typography::font (gui::TextStyle::body), cancel->getButtonText());
    CHECK (cancel->getWidth() >= label + 16);
    CHECK (cancel->getWidth() <= label + 28);
    auto* bar = findChild<juce::ProgressBar> (progress, "progress.bar");
    REQUIRE (bar != nullptr);
    CHECK (bar->getHeight() == 6);
    CHECK (cancel->getY() - bar->getBottom() > 28);
    cancel->onClick();
    fixture.executor.drain();
    CHECK_FALSE (fixture.app().job().has_value());
}

TEST_CASE ("The export menu lists formats and selections and asks where to save", "[gui][detail]")
{
    SharedLanguage english ("en");
    AppFixture fixture;
    const auto song = fixture.addSeparatedSong ({ StemKind::vocals, StemKind::instrumental }, "Export Me");
    FakeDialogs dialogs;
    gui::ExportMenu exportMenu (fixture.app(), dialogs, song.id);
    const auto menu = exportMenu.menu();

    const auto* toggle = findItem (menu, gui::ExportItems::practiceToggle);
    REQUIRE (toggle != nullptr);
    CHECK (toggle->text == "At Practice Speed and Pitch (100%, +0)");
    CHECK_FALSE (toggle->isEnabled); // not loaded, and the practice settings are neutral
    const auto* wav = findItem (menu, "WAV");
    const auto* mp3 = findItem (menu, "MP3");
    REQUIRE (wav != nullptr);
    REQUIRE (mp3 != nullptr);
    REQUIRE (wav->subMenu != nullptr);
    CHECK (itemNames (*wav->subMenu)
           == strings ({ "Vocals Only", "Backing Track (No Vocals)", "Current Mix", "Single Stem",
                                   juce::String::fromUTF8 ("All Stems to a Folder…") }));
    CHECK_FALSE (mp3->isEnabled); // no FFmpeg in the fixture
    CHECK (findItem (menu, "MP3 export needs FFmpeg (brew install ffmpeg)") != nullptr);

    exportMenu.perform (gui::ExportItems::id (0, gui::ExportItems::vocalsOnly));
    REQUIRE (dialogs.saveRequests.size() == 1);
    CHECK (dialogs.saveRequests[0].first == "Export Me - Vocals.wav");
    TempDir out;
    dialogs.saveRequests[0].second (out.file().getChildFile ("vocals.wav"));
    CHECK (fixture.app().exportInProgress());
    CHECK_FALSE (exportMenu.button().isEnabled());
    fixture.executor.drain();
    CHECK (out.file().getChildFile ("vocals.wav").existsAsFile());
    CHECK (exportMenu.button().isEnabled());

    exportMenu.perform (gui::ExportItems::id (1, gui::ExportItems::allStems));
    REQUIRE (dialogs.folderRequests.size() == 1);
    CHECK (dialogs.folderRequests[0].first == "Export Here");
    dialogs.folderRequests[0].second (out.file());
    fixture.executor.drain();
    CHECK (out.file().getChildFile ("Export Me - Stems").isDirectory());
}

TEST_CASE ("The practice-speed export toggle needs a loaded, changed song", "[gui][detail]")
{
    SharedLanguage english ("en");
    AppFixture fixture;
    const auto song = fixture.addSeparatedSong();
    FakeDialogs dialogs;
    gui::ExportMenu exportMenu (fixture.app(), dialogs, song.id);
    fixture.app().loadPlayer (song);
    fixture.executor.drain();
    fixture.app().setRate (0.75f);
    fixture.app().setPitch (-2);
    const auto menu = exportMenu.menu();
    const auto* toggle = findItem (menu, gui::ExportItems::practiceToggle);
    REQUIRE (toggle != nullptr);
    CHECK (toggle->text == "At Practice Speed and Pitch (75%, -2)");
    CHECK (toggle->isEnabled);
    CHECK_FALSE (toggle->isTicked);
    exportMenu.perform (gui::ExportItems::practiceToggle);
    CHECK (fixture.app().exportWithPracticeSettings);
    CHECK (findItem (exportMenu.menu(), gui::ExportItems::practiceToggle)->isTicked);
}

TEST_CASE ("The song info sheet saves trimmed values and needs a title", "[gui][detail]")
{
    SharedLanguage english ("en");
    AppFixture fixture;
    const auto song = fixture.addSong ("Old Title");
    fixture.app().setEditingInfoID (song.id);
    gui::SongInfoDialog dialog (fixture.app(), song);
    auto* title = findChild<juce::TextEditor> (dialog, "info.title");
    auto* artist = findChild<juce::TextEditor> (dialog, "info.artist");
    auto* save = findChild<juce::Button> (dialog, "info.save");
    REQUIRE (title != nullptr);
    REQUIRE (artist != nullptr);
    REQUIRE (save != nullptr);
    CHECK (title->getText() == "Old Title");
    CHECK (findChild<juce::Label> (dialog, "info.path")->getText() == juce::String (song.originalPath));
    // SongInfoSheet: a Form of regular (22 pt) fields 7 pt apart, natural-width buttons.
    CHECK (title->getHeight() == 22);
    CHECK (artist->getY() - title->getBottom() == 7);
    CHECK (save->getHeight() == 22);
    CHECK (save->getWidth() < 70);
    CHECK (dialog.getHeight() == 228);

    type (*title, "   ");
    CHECK_FALSE (save->isEnabled());
    type (*title, "Funk Practice");
    type (*artist, "Test Band");
    CHECK (save->isEnabled());
    save->onClick();
    fixture.executor.drain();
    CHECK (fixture.app().song (song.id)->title == "Funk Practice");
    CHECK (fixture.app().song (song.id)->artist == "Test Band");
    CHECK_FALSE (fixture.app().editingInfoID().has_value());

    fixture.app().setEditingInfoID (song.id);
    gui::SongInfoDialog second (fixture.app(), *fixture.app().song (song.id));
    findChild<juce::Button> (second, "info.cancel")->onClick();
    CHECK_FALSE (fixture.app().editingInfoID().has_value());
}

TEST_CASE ("The detail shows setup, progress or the practice slots", "[gui][detail]")
{
    SharedLanguage english ("en");
    AppFixture fixture;
    fixture.worker->catalog[1].id = "hold-max";
    fixture.app().connectWorker();
    fixture.executor.drain();
    const auto plain = fixture.addSong ("Plain");
    const auto separated = fixture.addSeparatedSong();
    FakeDialogs dialogs;
    gui::ViewSlots slots;
    slots.practice = [] (app::AppController&, const Uuid&) { return slotComponent ("practice", 300); };
    slots.mixer = [] (app::AppController&, const Uuid&) { return slotComponent ("mixer", 200); };

    gui::SongDetail setup (fixture.app(), dialogs, slots, plain.id);
    setup.setSize (800, 600);
    CHECK (setup.body() == gui::SongDetail::Body::setup);
    CHECK (setup.slot ("practice") == nullptr);
    CHECK (findChild<juce::Component> (setup, "detail.export") == nullptr);

    gui::SongDetail practice (fixture.app(), dialogs, slots, separated.id);
    practice.setSize (800, 600);
    CHECK (practice.body() == gui::SongDetail::Body::none); // not loaded yet
    fixture.app().loadPlayer (separated);
    fixture.executor.drain();
    CHECK (practice.body() == gui::SongDetail::Body::practice);
    REQUIRE (practice.slot ("practice") != nullptr);
    CHECK (practice.slot ("practice")->getName() == "practice");
    CHECK (practice.slot ("mixer")->getY() > practice.slot ("practice")->getBottom() - 1);
    // Empty slots get placeholders.
    REQUIRE (practice.slot ("takes") != nullptr);
    CHECK (dynamic_cast<gui::SlotPlaceholder*> (practice.slot ("takes")) != nullptr);
    CHECK (findChild<juce::Component> (practice, "detail.export") != nullptr);
    CHECK (findChild<juce::Component> (practice, "detail.focus")->isVisible());

    // A slot that grows moves the ones below it.
    const auto mixerY = practice.slot ("mixer")->getY();
    practice.slot ("practice")->setSize (practice.slot ("practice")->getWidth(), 400);
    CHECK (practice.slot ("mixer")->getY() == mixerY + 100);

    // Separate Again… adds the setup above the practice slots.
    REQUIRE (findItem (practice.optionsMenu(), juce::String::fromUTF8 ("Separate Again…")) != nullptr);
    CHECK (findItem (practice.optionsMenu(), "44.1 kHz") != nullptr);
    practice.setReseparating (true);
    CHECK (findChild<gui::SeparationSetup> (practice, "detail.setup") != nullptr);

    fixture.app().chooseGoal (PracticeGoal::backing);
    fixture.app().startSeparation (separated);
    CHECK (practice.body() == gui::SongDetail::Body::progress);
    CHECK_FALSE (practice.isReseparating());
    CHECK (findChild<gui::SeparationProgress> (practice, "detail.progress") != nullptr);
    fixture.app().cancelSeparation();
    fixture.executor.drain();
}

TEST_CASE ("The detail header toggles favourite and focus mode", "[gui][detail]")
{
    SharedLanguage english ("en");
    AppFixture fixture;
    const auto song = fixture.addSeparatedSong();
    fixture.app().selectSong (song.id);
    fixture.app().loadPlayer (song);
    fixture.executor.drain();
    FakeDialogs dialogs;
    gui::ViewSlots slots;
    gui::SongDetail detail (fixture.app(), dialogs, slots, song.id);
    detail.setSize (900, 600);

    auto* favorite = findChild<juce::Button> (detail, "detail.favorite");
    REQUIRE (favorite != nullptr);
    favorite->onClick();
    fixture.executor.drain();
    CHECK (fixture.app().song (song.id)->isFavorite);

    // One focus toggle: WP16's shared FocusModeButton.
    auto* focus = findChild<gui::FocusModeButton> (detail, "detail.focus");
    REQUIRE (focus != nullptr);
    int toggles = 0;
    std::function<void (juce::Component&)> count = [&] (juce::Component& c) {
        for (auto* child : c.getChildren())
        {
            if (auto* button = dynamic_cast<juce::TextButton*> (child); button != nullptr && button->getButtonText() == "Focus Mode")
                ++toggles;
            count (*child);
        }
    };
    count (detail);
    CHECK (toggles == 1);
    CHECK (focus->getButtonText() == "Focus Mode");
    // The tooltip names this platform's shortcut (⇧⌘F on macOS, Ctrl+Shift+F elsewhere).
    const auto shortcut = juce::KeyPress ('F', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0)
                              .getTextDescriptionWithIcons();
    CHECK (focus->getTooltip() == "Toggle focus (" + shortcut + ")");
    focus->clicked();
    CHECK (fixture.app().focusMode());
    CHECK (focus->getButtonText() == "Show Library");

    detail.performOption (1); // Edit Info…
    CHECK (fixture.app().editingInfoID() == std::optional<Uuid> (song.id));
}

TEST_CASE ("The detail header follows SongDetailView: no Guitar button, Export and options menus, focus with icon",
           "[gui][detail]")
{
    SharedLanguage english ("en");
    AppFixture fixture;
    const auto song = fixture.addSeparatedSong();
    fixture.app().selectSong (song.id);
    fixture.app().loadPlayer (song);
    fixture.executor.drain();
    FakeDialogs dialogs;
    gui::ViewSlots slots;
    gui::SongDetail detail (fixture.app(), dialogs, slots, song.id);
    detail.setSize (900, 600);

    // The Guitar item lives in the window toolbar only (RootComponent).
    CHECK (findChild<juce::Component> (detail, "detail.guitar") == nullptr);
    // Export: a bordered pull-down with the share icon and the tinted badge.
    auto* exportButton = findChild<gui::practice::IconButton> (detail, "detail.exportButton");
    REQUIRE (exportButton != nullptr);
    CHECK (exportButton->text() == "Export");
    CHECK (exportButton->menuIndicator() == gui::practice::IconButton::MenuIndicator::badge);
    // Options: the borderless "ellipsis.circle" menu with its chevron, no text.
    auto* options = findChild<gui::practice::IconButton> (detail, "detail.options");
    REQUIRE (options != nullptr);
    CHECK (options->text().isEmpty());
    CHECK (options->menuIndicator() == gui::practice::IconButton::MenuIndicator::chevron);
    CHECK (options->getTitle() == "Song options");
    auto* focus = findChild<juce::Button> (detail, "detail.focus");
    REQUIRE (focus != nullptr);
    CHECK (focus->isVisible());
    auto* favorite = findChild<juce::Button> (detail, "detail.favorite");
    REQUIRE (favorite != nullptr);
    // Left to right: favourite, Export, options, focus mode.
    CHECK (favorite->getRight() <= exportButton->getParentComponent()->getX());
    CHECK (exportButton->getParentComponent()->getRight() <= options->getX());
    CHECK (options->getRight() <= focus->getX());
}
