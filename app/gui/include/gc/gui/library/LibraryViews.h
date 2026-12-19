#pragma once

#include "gc/app/AppController.h"
#include "gc/gui/ArtworkComponent.h"
#include "gc/gui/Icons.h"
#include "gc/gui/library/Dialogs.h"
#include "gc/support/Localization.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <vector>

/* The library column views of Views/RootView.swift: sidebar, worker status,
   song list with its rows, and the empty-library placeholder. */
namespace gc::gui
{
/** Height a multi-line label needs at `width` to show all of its text, measured
    the way Label draws it (fitted text, one font height per line, inside its border). */
inline int fittedLabelHeight (const juce::Label& label, int width)
{
    const auto font = label.getFont();
    const auto border = label.getBorderSize();
    juce::GlyphArrangement glyphs;
    glyphs.addJustifiedText (font, label.getText(), 0.0f, 0.0f,
                             static_cast<float> (juce::jmax (10, width - border.getLeftAndRight())),
                             juce::Justification::left);
    const auto lines = juce::jmax (1, juce::roundToInt (glyphs.getBoundingBox (0, -1, true).getHeight() / font.getHeight()));
    return static_cast<int> (std::ceil (static_cast<float> (lines) * font.getHeight())) + border.getTopAndBottom() + 1;
}

// MARK: Toolbar

/** A borderless toolbar icon button (SwiftUI toolbar items), optionally with a
    menu chevron after the icon; highlighted while hovered or pressed. */
class ToolbarIconButton final : public juce::Button
{
public:
    ToolbarIconButton (const juce::String& componentID, Icon icon, bool withMenuChevron = false);

    void setIcon (Icon newIcon);
    /** Tinted (the app accent) instead of the secondary label colour. */
    void setTinted (bool shouldBeTinted);

    void paintButton (juce::Graphics&, bool isMouseOver, bool isButtonDown) override;

private:
    Icon icon;
    bool chevron, tinted = false;
};

/** A bordered push button with a leading symbol (SwiftUI `Label` in a button). */
class SymbolButton final : public juce::TextButton
{
public:
    SymbolButton() = default;
    void setIcon (Icon newIcon);
    void paintButton (juce::Graphics&, bool isMouseOver, bool isButtonDown) override;

private:
    std::optional<Icon> icon;
};

/** The toolbar band's mouse handling: drag the window by it, double-click to
    zoom (macOS); returns whether the event was in the band and handled. */
bool handleToolbarMouseDown (juce::Component& component, const juce::MouseEvent& event);
bool handleToolbarDoubleClick (juce::Component& component, const juce::MouseEvent& event);

// MARK: Worker status

/** "AI engine starting… / ready · CPU / unavailable" with a retry button
    (Swift `WorkerStatusView`). */
class WorkerStatusBadge final : public juce::Component,
                                private app::AppController::Listener,
                                private gc::Localization::Listener
{
public:
    explicit WorkerStatusBadge (app::AppController& controller);
    ~WorkerStatusBadge() override;

    juce::String text() const { return label.getText(); }

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

private:
    void appControllerChanged() override;
    void languageChanged() override { update(); }
    void update();

    app::AppController& app;
    juce::Label label;
    juce::TextButton retry;
    juce::Colour dot;
};

// MARK: Sidebar

/** Library sections, statistics, artists, the import buttons and the worker
    status (Swift `SidebarView`). The highlighted row follows
    `AppController::sidebarSelection()`. */
class Sidebar final : public juce::Component, private app::AppController::Listener, private gc::Localization::Listener
{
public:
    explicit Sidebar (app::AppController& controller);
    ~Sidebar() override;

    std::function<void()> onImportAudio, onImportFromWeb;

    /** The artist rows, in order (tests). */
    juce::StringArray artistNames() const;

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    class Row;
    void appControllerChanged() override;
    void languageChanged() override;
    void relabel();
    void rebuildArtists();
    void updateSelection();
    Row& addRow (const juce::String& id, app::SidebarItem item);

    app::AppController& app;
    juce::Label librarySection, studioSection, artistsSection;
    std::vector<std::unique_ptr<Row>> fixedRows, artistRows;
    std::vector<std::string> shownArtists;
    juce::Viewport viewport;
    juce::Component rows;
    SymbolButton importButton, webButton;
    WorkerStatusBadge status;
};

// MARK: Song list

/** What a song row shows (Swift `SongRow`). */
struct SongRowInfo
{
    enum class Progress
    {
        none,
        determinate,
        indeterminate
    };

    juce::String title, subtitle, duration;
    bool favorite = false;
    /** The takes are being saved before the song is removed. */
    bool savingTakes = false;
    Progress progress = Progress::none;
    double fraction = 0;
    /** 0 when the song has no stems (or is being separated). */
    int stemCount = 0;
    /** Stem names joined with " · ". */
    juce::String stemTooltip;
};

SongRowInfo songRowInfo (const app::AppController& app, const Song& song);

/** Context menu item ids of a song row. */
enum SongMenuItem : int
{
    songMenuEditInfo = 1,
    songMenuToggleFavorite,
    songMenuDeleteStems,
    songMenuRemove
};

juce::PopupMenu songContextMenu (const app::AppController& app, const Song& song);
void performSongMenuItem (app::AppController& app, Dialogs& dialogs, const Song& song, int item);
/** Asks before removing a song: with takes, offers to save them first. */
void confirmRemoval (app::AppController& app, Dialogs& dialogs, const Song& song);

/** The searchable, sortable song list (Swift `SongListView`): a search field
    and the sort menu above the list, an empty-state overlay, a context menu
    per row. Selecting a row selects the song in the controller; clicking the
    empty area below the rows keeps the selection (required selection). */
class SongList final : public juce::Component,
                       private juce::ListBoxModel,
                       private app::AppController::Listener,
                       private gc::Localization::Listener
{
public:
    static constexpr int rowHeight = 52;

    SongList (app::AppController& controller, Dialogs& dialogs);
    ~SongList() override;

    juce::ListBox& listBox() { return list; }
    juce::TextEditor& searchField() { return search; }
    juce::Button& sortButton() { return sort; }
    /** The sort menu (ticked item = current sort). Ids: 1 + LibrarySort. */
    juce::PopupMenu sortMenu() const;
    void applySort (int menuResult);
    /** The songs currently listed (the controller's visible songs). */
    const std::vector<Song>& rows() const { return shown; }
    /** "No matches" / "No Songs" overlay text, empty when songs are listed. */
    juce::String emptyTitle() const;
    /** The column's toolbar title (the Swift navigation title "Guitar Companion"). */
    juce::String headerTitle() const;
    /** Space kept free at the start of the toolbar row (the window controls and
        sidebar toggle when the sidebar is collapsed). */
    void setHeaderLeadingInset (int inset);
    int headerLeadingInset() const { return leadingInset; }

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void focusOfChildComponentChanged (FocusChangeType) override;

private:
    // ListBoxModel
    int getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
    void selectedRowsChanged (int lastRowSelected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    juce::String getTooltipForRow (int row) override;
    /** What a screen reader reads for a row (the Swift row's texts and labels). */
    juce::String getNameForRow (int row) override;
    void deleteKeyPressed (int row) override;

    void appControllerChanged() override;
    void languageChanged() override;
    void relabel();
    void refresh();
    void syncSelection();
    const juce::Image& artwork (const Song& song);

    app::AppController& app;
    Dialogs& dialogs;
    juce::TextEditor search;
    ToolbarIconButton sort;
    juce::TextButton clearFilters;
    juce::ListBox list;
    int leadingInset = 0;
    std::vector<Song> shown;
    std::map<std::string, juce::Image> artworkCache;
    bool syncing = false;
};

// MARK: Empty library

/** The welcome placeholder shown when no song is selected (Swift `EmptyLibraryView`). */
class EmptyLibrary final : public juce::Component, private gc::Localization::Listener
{
public:
    EmptyLibrary();
    ~EmptyLibrary() override;

    std::function<void()> onImportAudio, onImportFromWeb;

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

private:
    void languageChanged() override;
    void relabel();

    juce::Label title, text;
    juce::TextButton importButton, webButton;
};

/** Audio files among dropped or chosen paths (by extension, like the Swift drop target). */
std::vector<juce::File> importableFiles (const juce::StringArray& paths);
} // namespace gc::gui
