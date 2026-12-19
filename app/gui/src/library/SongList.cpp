#include "gc/gui/DisplayNames.h"
#include "gc/gui/Theme.h"
#include "gc/gui/Typography.h"
#include "gc/gui/library/LibraryViews.h"
#include "gc/import/AudioImporter.h"
#include "gc/library/TimeFormatting.h"

namespace gc::gui
{
namespace
{
    juce::String str (const std::string& text) { return juce::String::fromUTF8 (text.c_str()); }

} // namespace

SongRowInfo songRowInfo (const app::AppController& app, const Song& song)
{
    SongRowInfo info;
    info.title = str (song.title);
    info.subtitle = song.artist.empty() ? gc::tr ("Unknown Artist") : str (song.artist);
    info.duration = str (TimeFormatting::clock (song.durationSeconds));
    info.favorite = song.isFavorite;
    info.savingTakes = app.backingUpSongID() == song.id;
    if (const auto& job = app.job(); job && job->songID == song.id)
    {
        info.progress = job->fraction ? SongRowInfo::Progress::determinate : SongRowInfo::Progress::indeterminate;
        info.fraction = job->fraction.value_or (0.0);
        return info;
    }
    if (song.hasStems())
    {
        info.stemCount = static_cast<int> (song.stems.size());
        juce::StringArray names;
        for (auto kind : song.stemSummary())
            names.add (displayName (kind));
        info.stemTooltip = names.joinIntoString (juce::String::fromUTF8 (" · "));
    }
    return info;
}

juce::PopupMenu songContextMenu (const app::AppController& app, const Song& song)
{
    juce::PopupMenu menu;
    const auto canChange = app.canChangeSongFiles (song);
    menu.addItem (songMenuEditInfo, gc::tr ("Edit Info…"));
    menu.addItem (songMenuToggleFavorite, song.isFavorite ? gc::tr ("Remove from Favorites") : gc::tr ("Add to Favorites"));
    if (song.hasStems())
        menu.addItem (songMenuDeleteStems, gc::tr ("Delete Generated Stems"), canChange);
    menu.addSeparator();
    menu.addItem (songMenuRemove, gc::tr ("Remove from Library…"), canChange);
    return menu;
}

void performSongMenuItem (app::AppController& app, Dialogs& dialogs, const Song& song, int item)
{
    switch (item)
    {
        case songMenuEditInfo: app.setEditingInfoID (song.id); break;
        case songMenuToggleFavorite: app.toggleFavorite (song); break;
        case songMenuDeleteStems: app.deleteStems (song); break;
        case songMenuRemove: confirmRemoval (app, dialogs, song); break;
        default: break;
    }
}

void confirmRemoval (app::AppController& app, Dialogs& dialogs, const Song& song)
{
    const auto title = gc::tr ("Remove this song from the library?");
    if (song.takes.empty())
    {
        dialogs.ask (title, gc::tr ("The library copy and generated stems are deleted. Your original audio file is not touched."),
                     { gc::tr ("Remove"), gc::tr ("Cancel") }, [&app, song] (int choice) {
                         if (choice == 0)
                             app.deleteSong (song);
                     });
        return;
    }
    const auto message = gc::tr ("Removing “{1}” permanently deletes the library copy, stems and recordings ({2}). Save the "
                                 "recordings as WAV files first to keep them. Your original audio is untouched.",
                                 str (song.title), juce::String (static_cast<int> (song.takes.size())));
    dialogs.ask (title, message, { gc::tr ("Save Takes and Remove…"), gc::tr ("Delete Song and Takes"), gc::tr ("Cancel") },
                 [&app, &dialogs, song] (int choice) {
                     if (choice == 0)
                         dialogs.chooseFolder (gc::tr ("Save Takes and Remove"), [&app, song] (const juce::File& parent) {
                             app.backupAndDelete (song, parent);
                         });
                     else if (choice == 1)
                         app.deleteSong (song);
                 });
}

std::vector<juce::File> importableFiles (const juce::StringArray& paths)
{
    const auto& supported = AudioImporter::supportedExtensions();
    std::vector<juce::File> files;
    for (const auto& path : paths)
    {
        const juce::File file (path);
        const auto extension = file.getFileExtension().trimCharactersAtStart (".").toLowerCase().toStdString();
        if (std::find (supported.begin(), supported.end(), extension) != supported.end())
            files.push_back (file);
    }
    return files;
}

// MARK: SongList

SongList::SongList (app::AppController& controller, Dialogs& dialogsToUse)
    : app (controller), dialogs (dialogsToUse), sort ("songs.sort", Icon::arrowUpArrowDown, true)
{
    setName ("SongList");
    search.setComponentID ("songs.search");
    search.setFont (Typography::font (TextStyle::body));
    search.setIndents (24, 5); // room for the magnifying glass
    search.onTextChange = [this] {
        auto query = app.query();
        query.search = search.getText().toStdString();
        app.setQuery (query);
    };
    search.onEscapeKey = [this] { search.setText ({}, true); };
    addAndMakeVisible (search);

    sort.onClick = [this] {
        sortMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&sort),
                                  [safe = juce::Component::SafePointer<SongList> (this)] (int result) {
                                      if (safe != nullptr)
                                          safe->applySort (result);
                                  });
    };
    addAndMakeVisible (sort);

    list.setComponentID ("songs.list");
    list.setModel (this);
    list.setRowHeight (rowHeight);
    list.setOutlineThickness (0);
    list.setMultipleSelectionEnabled (false);
    addAndMakeVisible (list);

    clearFilters.setComponentID ("songs.clearFilters");
    clearFilters.onClick = [this] {
        auto query = app.query();
        query.clearFilters();
        app.setQuery (query);
    };
    addChildComponent (clearFilters);

    relabel();
    app.addListener (this);
    gc::Localization::shared().addListener (this);
    refresh();
    lookAndFeelChanged();
}

SongList::~SongList()
{
    gc::Localization::shared().removeListener (this);
    app.removeListener (this);
    list.setModel (nullptr);
}

juce::PopupMenu SongList::sortMenu() const
{
    juce::PopupMenu menu;
    menu.addSectionHeader (gc::tr ("Sort"));
    const std::pair<LibrarySort, juce::String> options[] = {
        { LibrarySort::dateImported, gc::tr ("Date Imported") },
        { LibrarySort::title, gc::tr ("Title") },
        { LibrarySort::artist, gc::tr ("Artist") },
    };
    for (const auto& [value, name] : options)
        menu.addItem (1 + static_cast<int> (value), name, true, app.query().sort == value);
    return menu;
}

void SongList::applySort (int menuResult)
{
    if (menuResult < 1 || menuResult > 3)
        return;
    auto query = app.query();
    query.sort = static_cast<LibrarySort> (menuResult - 1);
    app.setQuery (query);
}

juce::String SongList::headerTitle() const { return gc::tr ("Guitar Companion"); }

void SongList::setHeaderLeadingInset (int inset)
{
    if (leadingInset == inset)
        return;
    leadingInset = inset;
    repaint();
}

void SongList::focusOfChildComponentChanged (FocusChangeType) { list.repaint(); }

void SongList::mouseDown (const juce::MouseEvent& event) { handleToolbarMouseDown (*this, event); }

void SongList::mouseDoubleClick (const juce::MouseEvent& event) { handleToolbarDoubleClick (*this, event); }

juce::String SongList::emptyTitle() const
{
    if (! shown.empty())
        return {};
    return app.query().isFiltered() ? gc::tr ("No matches") : gc::tr ("No Songs");
}

void SongList::appControllerChanged() { refresh(); }

void SongList::languageChanged()
{
    relabel();
    list.repaint();
    repaint();
}

void SongList::relabel()
{
    search.setTextToShowWhenEmpty (gc::tr ("Title, artist or album"), Theme::colour (*this, secondaryTextColourId));
    sort.setTooltip (gc::tr ("Sort"));
    sort.setTitle (gc::tr ("Sort")); // Swift Label("Sort", systemImage:) with .iconOnly
    search.setTitle (gc::tr ("Title, artist or album")); // Swift .searchable prompt
    clearFilters.setButtonText (gc::tr ("Clear filters"));
}

void SongList::refresh()
{
    const auto searchText = juce::String::fromUTF8 (app.query().search.c_str());
    if (search.getText() != searchText)
        search.setText (searchText, false);

    auto visible = app.visibleSongs();
    if (visible != shown)
    {
        shown = std::move (visible);
        list.updateContent();
    }
    list.repaint();
    clearFilters.setVisible (shown.empty() && app.query().isFiltered());
    syncSelection();
    resized();
    repaint();
}

void SongList::syncSelection()
{
    const juce::ScopedValueSetter<bool> guard (syncing, true);
    const auto& selected = app.selectedSongID();
    int row = -1;
    for (size_t i = 0; i < shown.size(); ++i)
        if (selected && shown[i].id == *selected)
            row = static_cast<int> (i);
    if (row >= 0)
    {
        if (list.getSelectedRow() != row)
            list.selectRow (row);
    }
    else if (list.getNumSelectedRows() > 0)
    {
        list.deselectAllRows();
    }
}

int SongList::getNumRows() { return static_cast<int> (shown.size()); }

const juce::Image& SongList::artwork (const Song& song)
{
    const auto key = song.id.upperString() + (song.artworkFileName ? *song.artworkFileName : std::string());
    auto found = artworkCache.find (key);
    if (found == artworkCache.end())
    {
        juce::Image image;
        if (const auto file = app.artworkFile (song); file && file->existsAsFile())
            image = juce::ImageFileFormat::loadFrom (*file);
        found = artworkCache.emplace (key, image).first;
    }
    return found->second;
}

juce::String SongList::getNameForRow (int row)
{
    if (row < 0 || row >= static_cast<int> (shown.size()))
        return {};
    const auto& song = shown[static_cast<size_t> (row)];
    const auto info = songRowInfo (app, song);
    juce::StringArray parts { info.title, info.subtitle };
    if (info.savingTakes)
        parts.add (gc::tr ("Saving takes…"));
    if (info.favorite)
        parts.add (gc::tr ("Favorite"));
    parts.add (info.duration);
    if (info.stemCount > 0)
        for (auto kind : song.stemSummary())
            parts.add (displayName (kind));
    return parts.joinIntoString (", ");
}

void SongList::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected)
{
    if (row < 0 || row >= static_cast<int> (shown.size()))
        return;
    const auto& song = shown[static_cast<size_t> (row)];
    const auto info = songRowInfo (app, song);
    // The list row inset of a macOS sidebar-style List (Swift: 10 pt each side).
    auto bounds = juce::Rectangle<int> (0, 0, width, height).withTrimmedLeft (10).withTrimmedRight (11);

    // Selection: the accent blue with white text while the list has the focus,
    // the unemphasized grey otherwise (NSTableView).
    const auto emphasized = selected && list.hasKeyboardFocus (true);
    if (selected)
    {
        g.setColour (Theme::colour (*this, emphasized ? selectionColourId : selectionUnfocusedColourId));
        g.fillRoundedRectangle (bounds.toFloat(), 6.0f);
    }
    bounds.reduce (6, 0);

    // ArtworkView(size: 38).
    const auto art = bounds.removeFromLeft (38).withSizeKeepingCentre (38, 38).toFloat();
    ArtworkComponent placeholder;
    placeholder.setBounds (art.toNearestInt());
    if (const auto& image = artwork (song); image.isValid())
        placeholder.setImage (image);
    {
        juce::Graphics::ScopedSaveState state (g);
        g.setOrigin (art.toNearestInt().getTopLeft());
        placeholder.setLookAndFeel (&getLookAndFeel());
        placeholder.paint (g);
        placeholder.setLookAndFeel (nullptr);
    }
    bounds.removeFromLeft (10);
    bounds.removeFromRight (2);

    const auto primary = emphasized ? juce::Colours::white : Theme::colour (*this, primaryTextColourId);
    const auto secondary = emphasized ? juce::Colours::white.withAlpha (0.8f) : Theme::colour (*this, secondaryTextColourId);

    // Trailing column: duration (.caption) over the stem count (.caption.weight(.medium)) or the progress.
    const auto captionFont = Typography::font (TextStyle::caption);
    const auto countFont = Typography::font (TextStyle::caption, FontWeight::medium);
    const auto count = juce::String (info.stemCount);
    const auto trailingWidth = juce::jmax (juce::GlyphArrangement::getStringWidthInt (captionFont, info.duration),
                                           info.stemCount > 0 ? juce::GlyphArrangement::getStringWidthInt (countFont, count) + 18 : 0,
                                           info.progress != SongRowInfo::Progress::none ? 40 : 0);
    auto trailing = bounds.removeFromRight (trailingWidth);
    const auto centreY = height / 2;
    const auto twoLines = info.stemCount > 0 || info.progress != SongRowInfo::Progress::none;
    g.setColour (primary);
    g.setFont (captionFont);
    g.drawText (info.duration, trailing.withHeight (14).withCentre ({ trailing.getCentreX(), twoLines ? centreY - 8 : centreY }),
                juce::Justification::centredRight);
    auto bottom = trailing.withHeight (14).withCentre ({ trailing.getCentreX(), centreY + 9 });
    if (info.progress != SongRowInfo::Progress::none)
    {
        const auto bar = bottom.removeFromRight (40).withSizeKeepingCentre (40, 4).toFloat();
        g.setColour (secondary.withMultipliedAlpha (0.4f));
        g.fillRoundedRectangle (bar, 2.0f);
        g.setColour (emphasized ? juce::Colours::white : Theme::colour (*this, accentColourId));
        if (info.progress == SongRowInfo::Progress::determinate)
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * static_cast<float> (info.fraction)), 2.0f);
        else
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * 0.35f).withX (bar.getX() + bar.getWidth() * 0.3f), 2.0f);
    }
    else if (info.stemCount > 0)
    {
        g.setFont (countFont);
        const auto textWidth = juce::GlyphArrangement::getStringWidthInt (countFont, count) + 1;
        auto area = bottom.removeFromRight (textWidth + 18);
        g.drawText (count, area.removeFromRight (textWidth), juce::Justification::centredRight);
        drawIcon (g, Icon::stack3d, area.removeFromLeft (13).withSizeKeepingCentre (12, 12).toFloat(), 1.2f);
    }
    bounds.removeFromRight (4);

    // Star (.caption2, yellow) and the saving indicator before the trailing column.
    if (info.favorite)
    {
        g.setColour (juce::Colour (0xffffcc00));
        drawIcon (g, Icon::starFill, bounds.removeFromRight (12).withSizeKeepingCentre (11, 11).toFloat());
        bounds.removeFromRight (4);
    }
    if (info.savingTakes)
    {
        g.setColour (secondary);
        g.setFont (captionFont);
        g.drawText (gc::tr ("Saving takes…"), bounds.removeFromRight (80), juce::Justification::centredRight);
    }

    // Title (.body.weight(.medium)) and artist (.caption, secondary), 2 pt apart.
    auto text = bounds.withSizeKeepingCentre (bounds.getWidth(), 32);
    g.setColour (primary);
    g.setFont (Typography::font (TextStyle::body, FontWeight::medium));
    g.drawText (info.title, text.removeFromTop (17), juce::Justification::centredLeft, true);
    text.removeFromTop (2);
    g.setColour (secondary);
    g.setFont (captionFont);
    g.drawText (info.subtitle, text, juce::Justification::centredLeft, true);
}

void SongList::selectedRowsChanged (int lastRowSelected)
{
    if (syncing)
        return;
    if (lastRowSelected < 0 || lastRowSelected >= static_cast<int> (shown.size()))
    {
        // Required selection: the list never clears the controller's selection.
        syncSelection();
        return;
    }
    const auto id = shown[static_cast<size_t> (lastRowSelected)].id;
    if (app.selectedSongID() != id)
        app.selectSong (id);
}

void SongList::listBoxItemClicked (int row, const juce::MouseEvent& event)
{
    if (! event.mods.isPopupMenu() || row < 0 || row >= static_cast<int> (shown.size()))
        return;
    const auto song = shown[static_cast<size_t> (row)];
    songContextMenu (app, song).showMenuAsync (juce::PopupMenu::Options(),
                                               [safe = juce::Component::SafePointer<SongList> (this), song] (int item) {
                                                   if (safe != nullptr)
                                                       performSongMenuItem (safe->app, safe->dialogs, song, item);
                                               });
}

juce::String SongList::getTooltipForRow (int row)
{
    if (row < 0 || row >= static_cast<int> (shown.size()))
        return {};
    return songRowInfo (app, shown[static_cast<size_t> (row)]).stemTooltip;
}

void SongList::deleteKeyPressed (int row)
{
    if (row >= 0 && row < static_cast<int> (shown.size()) && app.canChangeSongFiles (shown[static_cast<size_t> (row)]))
        confirmRemoval (app, dialogs, shown[static_cast<size_t> (row)]);
}

void SongList::paint (juce::Graphics& g)
{
    g.fillAll (Theme::colour (*this, contentBackgroundColourId));
    // The column's toolbar: the navigation title, with the sort menu on the right.
    auto band = getLocalBounds().removeFromTop (Theme::toolbarHeight);
    g.setColour (Theme::colour (*this, toolbarBackgroundColourId));
    g.fillRect (band);
    g.setColour (Theme::colour (*this, separatorColourId));
    g.fillRect (band.removeFromBottom (1));
    g.setColour (Theme::colour (*this, primaryTextColourId));
    g.setFont (Typography::font (TextStyle::title3, FontWeight::semibold));
    g.drawText (headerTitle(), band.withTrimmedLeft (10 + leadingInset).withRight (sort.getX() - 4),
                juce::Justification::centredLeft, true);

}

void SongList::paintOverChildren (juce::Graphics& g)
{
    g.setColour (Theme::colour (*this, separatorColourId));
    g.fillRect (getWidth() - 1, 0, 1, getHeight());
    // The search field's magnifying glass.
    if (search.isVisible())
    {
        g.setColour (Theme::colour (*this, secondaryTextColourId));
        drawIcon (g, Icon::magnifyingGlass, juce::Rectangle<float> (13.0f, 13.0f).withCentre ({ (float) search.getX() + 13.0f, (float) search.getBounds().getCentreY() }), 1.3f);
    }

    const auto title = emptyTitle();
    if (title.isEmpty())
        return;
    // ContentUnavailableView: symbol, title (.title3 bold), description (.title3), secondary.
    auto area = list.getBounds().withSizeKeepingCentre (list.getWidth() - 40, 140);
    const auto symbol = area.removeFromTop (44).toFloat().withSizeKeepingCentre (40.0f, 40.0f);
    g.setColour (Theme::colour (*this, secondaryTextColourId));
    drawIcon (g, app.query().isFiltered() ? Icon::magnifyingGlass : Icon::musicNote, symbol, 2.6f);
    area.removeFromTop (8);
    g.setFont (Typography::font (TextStyle::title3, FontWeight::bold));
    g.drawText (title, area.removeFromTop (22), juce::Justification::centred);
    if (! app.query().isFiltered())
    {
        g.setFont (Typography::font (TextStyle::title3));
        g.drawFittedText (gc::tr ("Drop audio files here or use Import."), area.removeFromTop (44), juce::Justification::centredTop, 2);
    }
}

void SongList::lookAndFeelChanged()
{
    list.setColour (juce::ListBox::backgroundColourId, Theme::colour (*this, contentBackgroundColourId));
    // The macOS search field: a soft grey fill, no rim.
    search.setColour (juce::TextEditor::backgroundColourId,
                      Theme::colour (*this, contentBackgroundColourId)
                          .overlaidWith (Theme::colour (*this, primaryTextColourId).withAlpha (0.06f)));
    search.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    // Typed text keeps the colour it was inserted with; re-colour it for the new theme.
    search.applyColourToAllText (Theme::colour (*this, primaryTextColourId), false);
    relabel();
}

void SongList::resized()
{
    auto bounds = getLocalBounds().withTrimmedRight (1);
    auto band = bounds.removeFromTop (Theme::toolbarHeight);
    sort.setBounds (band.removeFromRight (15 + 40).removeFromLeft (40).withSizeKeepingCentre (40, 28));
    // .searchable: a rounded search field under the toolbar.
    search.setBounds (bounds.removeFromTop (8 + 28).withTrimmedTop (8).reduced (10, 0));
    bounds.removeFromTop (6);
    list.setBounds (bounds);
    const auto overlay = list.getBounds().withSizeKeepingCentre (list.getWidth() - 40, 140);
    clearFilters.setBounds (overlay.withTrimmedTop (82).withSizeKeepingCentre (140, 24));
}
} // namespace gc::gui
