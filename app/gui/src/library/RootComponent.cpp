#include "gc/gui/library/RootComponent.h"

#include "gc/gui/Theme.h"
#include "gc/gui/detail/DetailViews.h"
#include "gc/gui/platform/WindowChrome.h"

namespace gc::gui
{
// MARK: SheetOverlay

SheetOverlay::SheetOverlay (std::unique_ptr<juce::Component> content) : card (std::move (content))
{
    setName ("Sheet");
    addAndMakeVisible (*card);
    setWantsKeyboardFocus (false);
}

void SheetOverlay::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.28f));
    // Soft shadow under the card.
    juce::DropShadow (juce::Colours::black.withAlpha (0.35f), 18, { 0, 6 }).drawForRectangle (g, card->getBounds());
}

void SheetOverlay::resized()
{
    const auto width = juce::jmin (card->getWidth(), getWidth() - 40);
    card->setBounds ((getWidth() - width) / 2, juce::jmax (20, getHeight() / 6), width, card->getHeight());
}

// MARK: RootComponent

RootComponent::RootComponent (app::AppController& controller, Dialogs& dialogsToUse, ViewSlots viewSlots)
    : app (controller), dialogs (dialogsToUse), slots (std::move (viewSlots)), side (controller), list (controller, dialogsToUse)
{
    setName ("RootComponent");
    side.onImportAudio = [this] { showImportChooser(); };
    side.onImportFromWeb = [this] { app.setURLImportPresented (true); };
    addAndMakeVisible (side);
    addAndMakeVisible (list);

    // Toolbar items (Swift: the split view's sidebar toggle and the detail's
    // primary action, the guitar window).
    sidebarToggle.onClick = [this] { setSidebarShown (! sidebarShown); };
    guitarButton.onClick = [this] { app.setShowGuitarPanel (true); };
    addAndMakeVisible (sidebarToggle);
    addAndMakeVisible (guitarButton);
    languageChanged();
    gc::Localization::shared().addListener (this);

    lastSelection = app.selectedSongID();
    app.addListener (this);
    setSize (defaultWidth, defaultHeight);
    appControllerChanged();
}

RootComponent::~RootComponent()
{
    gc::Localization::shared().removeListener (this);
    app.removeListener (this);
    if (transport != nullptr)
        transport->removeComponentListener (this);
    sheetView.reset();
    retiredSheet.reset();
    detailView.reset();
    transport.reset();
}

void RootComponent::languageChanged()
{
    sidebarToggle.setTooltip (gc::tr ("Toggle Sidebar"));
    sidebarToggle.setTitle (gc::tr ("Toggle Sidebar"));
    guitarButton.setTitle (gc::tr ("Guitar"));
    guitarButton.setTooltip (gc::tr ("Guitar input, tuner and effects"));
}

void RootComponent::setSidebarShown (bool shouldShow)
{
    if (sidebarShown == shouldShow)
        return;
    sidebarShown = shouldShow;
    side.setVisible (sidebarShown && ! focus);
    resized();
}

void RootComponent::showImportChooser()
{
    dialogs.chooseAudioFiles ([safe = juce::Component::SafePointer<RootComponent> (this)] (std::vector<juce::File> files) {
        if (safe != nullptr && ! files.empty())
            safe->app.importFiles (files);
    });
}

SongDetail* RootComponent::songDetail() const { return dynamic_cast<SongDetail*> (detailView.get()); }

bool RootComponent::isInterestedInFileDrag (const juce::StringArray& files) { return ! importableFiles (files).empty(); }

void RootComponent::filesDropped (const juce::StringArray& files, int, int)
{
    const auto audio = importableFiles (files);
    if (! audio.empty())
        app.importFiles (audio);
}

void RootComponent::appControllerChanged()
{
    if (app.selectedSongID() != lastSelection)
        selectionChanged();
    // The studio runtime shows the guitar window while the flag is on (closing
    // it clears the flag); turning the flag on also brings the window forward.
    if (app.showGuitarPanel() != guitarPanel)
    {
        guitarPanel = app.showGuitarPanel();
        if (guitarPanel && slots.showGuitarWindow)
            slots.showGuitarWindow();
    }
    updateDetail();
    updateTransport();
    updateSheet();
    updateAlert();
    updateWindowTitle();
    if (focus != app.focusMode())
    {
        focus = app.focusMode();
        side.setVisible (! focus && sidebarShown);
        list.setVisible (! focus);
        sidebarToggle.setVisible (! focus);
    }
    resized();
}

void RootComponent::updateWindowTitle()
{
    auto* window = findParentComponentOfClass<juce::DocumentWindow>();
    if (window == nullptr)
        return;
    if (appTitle.isEmpty())
        appTitle = window->getName();
    juce::String title = appTitle;
    if (! app.showStatistics())
        if (const auto song = app.selectedSong())
        {
            title = juce::String::fromUTF8 (song->title.c_str());
            if (! song->artist.empty())
                title << juce::String::fromUTF8 (" — ") << juce::String::fromUTF8 (song->artist.c_str());
        }
    if (window->getName() != title)
        window->setName (title);
}

void RootComponent::selectionChanged()
{
    lastSelection = app.selectedSongID();
    if (lastSelection && app.showStatistics())
    {
        const auto& query = app.query();
        app.setSidebarSelection (query.artist ? app::SidebarItem::forArtist (*query.artist)
                                              : app::SidebarItem::forSection (query.section));
    }
    if (app.focusMode())
        app.setFocusMode (false);
    if (const auto song = app.selectedSong(); song && song->hasStems() && ! (app.job() && app.job()->songID == song->id)
                                              && app.loadedSongID() != song->id)
        app.loadPlayer (*song);
}

void RootComponent::updateDetail()
{
    juce::String key;
    const auto song = app.selectedSong();
    if (app.showStatistics())
        key = "statistics";
    else if (song)
        key = "song:" + juce::String (song->id.upperString());
    else
        key = "empty";
    if (key == detailKey && detailView != nullptr)
        return;
    detailKey = key;
    detailView.reset();
    if (key == "statistics")
    {
        detailView = makeSlot (slots.statistics, app, "statistics", 300);
    }
    else if (song)
    {
        detailView = std::make_unique<SongDetail> (app, dialogs, slots, song->id);
    }
    else
    {
        auto empty = std::make_unique<EmptyLibrary>();
        empty->onImportAudio = [this] { showImportChooser(); };
        empty->onImportFromWeb = [this] { app.setURLImportPresented (true); };
        detailView = std::move (empty);
    }
    addAndMakeVisible (*detailView);
    if (sheetView != nullptr)
        sheetView->toFront (false);
}

void RootComponent::updateTransport()
{
    if (app.loadedSongID().has_value() == (transport != nullptr))
        return;
    if (transport != nullptr)
    {
        transport->removeComponentListener (this);
        transport.reset();
        return;
    }
    transport = makeSlot (slots.transportBar, app, "transportBar", 52);
    transport->addComponentListener (this);
    addAndMakeVisible (*transport);
    if (sheetView != nullptr)
        sheetView->toFront (false);
}

void RootComponent::updateSheet()
{
    SheetKind wanted = SheetKind::none;
    std::optional<Uuid> songID;
    if (const auto& editing = app.editingInfoID(); editing && app.song (*editing))
    {
        wanted = SheetKind::songInfo;
        songID = editing;
    }
    else if (app.isURLImportPresented())
    {
        wanted = SheetKind::webImport;
    }
    else if (app.editingLyrics() && app.selectedSong())
    {
        wanted = SheetKind::lyricsEditor;
        songID = app.selectedSongID();
    }
    if (wanted == sheetKind && songID == sheetSong)
        return;

    if (sheetView != nullptr)
    {
        // The sheet may be closing from inside one of its own callbacks:
        // hide it now and delete it later.
        sheetView->setVisible (false);
        retiredSheet = std::move (sheetView);
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<RootComponent> (this)] {
            if (safe != nullptr)
                safe->retiredSheet.reset();
        });
    }
    sheetKind = wanted;
    sheetSong = songID;
    switch (wanted)
    {
        case SheetKind::none: break;
        case SheetKind::songInfo: showSheet (wanted, std::make_unique<SongInfoDialog> (app, *app.song (*songID))); break;
        case SheetKind::webImport: showSheet (wanted, std::make_unique<WebImportDialog> (app)); break;
        case SheetKind::lyricsEditor: showSheet (wanted, makeSlot (slots.lyricsEditor, app, *songID, "lyricsEditor", 420)); break;
    }
}

void RootComponent::showSheet (SheetKind, std::unique_ptr<juce::Component> content)
{
    sheetView = std::make_unique<SheetOverlay> (std::move (content));
    addAndMakeVisible (*sheetView);
    sheetView->setBounds (getLocalBounds());
    sheetView->toFront (true);
}

void RootComponent::updateAlert()
{
    const auto& alert = app.alert();
    if (! alert || alertShown)
        return;
    alertShown = true;
    const auto offerLog = alert->offerLog;
    juce::StringArray buttons;
    if (offerLog)
        buttons.add (gc::tr ("Show Log"));
    buttons.add (gc::tr ("OK"));
    dialogs.ask (juce::String::fromUTF8 (alert->title.c_str()), juce::String::fromUTF8 (alert->message.c_str()), buttons,
                 [safe = juce::Component::SafePointer<RootComponent> (this), offerLog] (int choice) {
                     if (safe == nullptr)
                         return;
                     auto& controller = safe->app;
                     safe->alertShown = false;
                     controller.dismissAlert();
                     if (offerLog && choice == 0 && controller.onReveal)
                         controller.onReveal (controller.workerLog());
                 });
}

void RootComponent::componentMovedOrResized (juce::Component&, bool, bool wasResized)
{
    if (wasResized)
        resized();
}

int RootComponent::toolbarLeadingEdge()
{
    // macOS: clear of the traffic lights in the transparent title bar.
    const auto lights = platform::trafficLightsTrailingEdge (*this);
    return lights > 0 ? lights + 17 : 10;
}

void RootComponent::paint (juce::Graphics& g)
{
    g.fillAll (Theme::colour (*this, windowBackgroundColourId));
    // The detail column's part of the toolbar band.
    const auto detailX = detailView != nullptr ? detailView->getX() : 0;
    auto band = juce::Rectangle<int> (detailX, 0, getWidth() - detailX, toolbarHeight);
    g.setColour (Theme::colour (*this, toolbarBackgroundColourId));
    g.fillRect (band);
    g.setColour (Theme::colour (*this, separatorColourId));
    g.fillRect (band.removeFromBottom (1));
}

void RootComponent::lookAndFeelChanged() { repaint(); }

void RootComponent::mouseDown (const juce::MouseEvent& event) { handleToolbarMouseDown (*this, event); }

void RootComponent::mouseDoubleClick (const juce::MouseEvent& event) { handleToolbarDoubleClick (*this, event); }

void RootComponent::resized()
{
    auto bounds = getLocalBounds();
    const auto leading = toolbarLeadingEdge();
    const auto toggle = juce::Rectangle<int> (leading, (toolbarHeight - 28) / 2, 30, 28);
    sidebarToggle.setBounds (toggle);
    if (! focus)
    {
        if (sidebarShown)
            side.setBounds (bounds.removeFromLeft (sidebarWidth));
        list.setBounds (bounds.removeFromLeft (listWidth));
        list.setHeaderLeadingInset (sidebarShown ? 0 : toggle.getRight() + 8);
    }
    // The detail's toolbar: its first item at the column's leading edge (or
    // after the window controls in focus mode).
    const auto detailLeading = focus ? leading : bounds.getX() + 12;
    guitarButton.setBounds (detailLeading, (toolbarHeight - 28) / 2, 30, 28);
    bounds.removeFromTop (toolbarHeight);
    if (transport != nullptr)
    {
        transport->removeComponentListener (this);
        transport->setBounds (bounds.removeFromBottom (transport->getHeight()));
        transport->addComponentListener (this);
    }
    if (detailView != nullptr)
        detailView->setBounds (bounds);
    if (sheetView != nullptr)
        sheetView->setBounds (getLocalBounds());
    sidebarToggle.toFront (false);
    if (sheetView != nullptr)
        sheetView->toFront (false);
    repaint();
}
} // namespace gc::gui
