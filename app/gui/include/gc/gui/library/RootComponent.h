#pragma once

#include "gc/app/AppController.h"
#include "gc/gui/Theme.h"
#include "gc/gui/detail/ViewSlots.h"
#include "gc/gui/library/Dialogs.h"
#include "gc/gui/library/LibraryViews.h"
#include "gc/support/Localization.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <optional>

namespace gc::gui
{
class SongDetail;

/** A card shown over the window with the rest dimmed (a macOS sheet). Owns
    its content; the content's size is the card's size. */
class SheetOverlay final : public juce::Component
{
public:
    explicit SheetOverlay (std::unique_ptr<juce::Component> content);

    juce::Component& content() { return *card; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    std::unique_ptr<juce::Component> card;
};

/** Address field, rights confirmation and progress for a web import (Swift
    `WebImportSheet`). Import stays disabled until yt-dlp (with FFmpeg) is
    installed, the user confirmed the permission and the address is a valid
    http(s) URL; the download starts with `DownloadPermission::confirmedByUser`.
    Closes itself (`setURLImportPresented (false)`) when a download ends
    without an alert. */
class WebImportDialog final : public juce::Component,
                              private app::AppController::Listener,
                              private gc::Localization::Listener
{
public:
    explicit WebImportDialog (app::AppController& controller);
    ~WebImportDialog() override;

    bool canImport() const;

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

private:
    void appControllerChanged() override;
    void languageChanged() override;
    void relabel();
    void update();

    app::AppController& app;
    juce::Label title, missingTools, caption, downloading;
    juce::TextEditor address;
    juce::ToggleButton permission;
    juce::TextButton cancel, import;
    bool wasInProgress = false;
};

/** The main window's content (Swift `RootView`): sidebar | song list | detail,
    with the transport bar under the detail while a song is loaded. Focus mode
    shows only the detail. Shows the sheets (song info, web import, lyrics
    editor) and alerts the controller asks for, accepts dropped audio files and
    reacts to selection changes like the Swift view: a newly selected song
    leaves statistics and focus mode and is loaded when it has stems. */
class RootComponent final : public juce::Component,
                            public juce::FileDragAndDropTarget,
                            private juce::ComponentListener,
                            private app::AppController::Listener,
                            private gc::Localization::Listener
{
public:
    // WindowGroup.defaultSize and the NavigationSplitView ideal column widths.
    static constexpr int defaultWidth = 1320;
    static constexpr int defaultHeight = 820;
    static constexpr int sidebarWidth = 200;
    static constexpr int listWidth = 300;
    static constexpr int toolbarHeight = Theme::toolbarHeight;

    RootComponent (app::AppController& controller, Dialogs& dialogs, ViewSlots slots = {});
    ~RootComponent() override;

    /** The open panel for audio files (Import Audio… command). */
    void showImportChooser();

    Sidebar& sidebar() { return side; }
    SongList& songList() { return list; }
    /** The song detail when a song is shown, else nullptr. */
    SongDetail* songDetail() const;
    /** What the detail column shows now (song detail, statistics or the empty library). */
    juce::Component* detail() const { return detailView.get(); }
    juce::Component* transportBar() const { return transport.get(); }
    /** The open sheet, if any. */
    SheetOverlay* sheet() const { return sheetView.get(); }

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    /** Shows or hides the sidebar column (the toolbar's sidebar toggle). */
    void setSidebarShown (bool shouldShow);
    bool isSidebarShown() const { return sidebarShown; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    enum class SheetKind
    {
        none,
        songInfo,
        webImport,
        lyricsEditor
    };

    void appControllerChanged() override;
    void languageChanged() override;
    void componentMovedOrResized (juce::Component&, bool wasMoved, bool wasResized) override;
    void selectionChanged();
    void updateDetail();
    void updateTransport();
    void updateSheet();
    void updateAlert();
    /** The window shows the song's title and artist (Swift navigationTitle /
        navigationSubtitle), otherwise its original name. */
    void updateWindowTitle();
    void parentHierarchyChanged() override
    {
        updateWindowTitle();
        resized();
    }
    /** Where the toolbar's own items may start (clear of the window controls). */
    int toolbarLeadingEdge();
    void showSheet (SheetKind kind, std::unique_ptr<juce::Component> content);

    app::AppController& app;
    Dialogs& dialogs;
    ViewSlots slots;
    Sidebar side;
    SongList list;
    ToolbarIconButton sidebarToggle { "toolbar.sidebar", Icon::sidebarLeft };
    ToolbarIconButton guitarButton { "toolbar.guitar", Icon::guitars };
    bool sidebarShown = true;
    std::unique_ptr<juce::Component> detailView, transport;
    std::unique_ptr<SheetOverlay> sheetView, retiredSheet;
    std::optional<Uuid> sheetSong;
    juce::String detailKey;
    SheetKind sheetKind = SheetKind::none;
    std::optional<Uuid> shownSong, lastSelection;
    juce::String appTitle;
    bool focus = false, alertShown = false, guitarPanel = false;
};
} // namespace gc::gui
