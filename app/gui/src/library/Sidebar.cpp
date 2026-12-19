#include "gc/gui/Theme.h"
#include "gc/gui/Typography.h"
#include "gc/gui/library/LibraryViews.h"

namespace gc::gui
{
namespace
{
    // macOS 27 sidebar metrics, measured in the Swift app (points).
    constexpr int rowHeight = 28;
    constexpr int sectionHeight = 18;
    constexpr int sectionGap = 13;
    constexpr int rowInset = 10;
} // namespace

/** A sidebar row (Swift `Label` in a sidebar `List`): tinted symbol and title,
    the neutral sidebar selection behind the selected one. */
class Sidebar::Row final : public juce::Button
{
public:
    Row (Icon rowIcon, app::SidebarItem rowItem) : juce::Button ({}), icon (rowIcon), item (std::move (rowItem))
    {
        setClickingTogglesState (false);
    }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto bounds = getLocalBounds().toFloat();
        if (getToggleState())
        {
            g.setColour (Theme::colour (*this, sidebarSelectionColourId));
            g.fillRoundedRectangle (bounds, 8.0f);
        }
        else if (down)
        {
            g.setColour (Theme::colour (*this, sidebarSelectionColourId).withMultipliedAlpha (0.6f));
            g.fillRoundedRectangle (bounds, 8.0f);
        }
        juce::ignoreUnused (over);
        g.setColour (Theme::colour (*this, accentColourId));
        drawIcon (g, icon, { 7.0f, bounds.getCentreY() - 9.0f, 18.0f, 18.0f }, 1.25f);
        g.setColour (Theme::colour (*this, primaryTextColourId));
        g.setFont (Typography::font (TextStyle::body, getToggleState() ? FontWeight::semibold : FontWeight::regular));
        g.drawText (getButtonText(), getLocalBounds().withTrimmedLeft (31).withTrimmedRight (6), juce::Justification::centredLeft,
                    true);
    }

    Icon icon;
    app::SidebarItem item;
};

Sidebar::Sidebar (app::AppController& controller) : app (controller), status (controller)
{
    setName ("Sidebar");
    for (auto* label : { &librarySection, &studioSection, &artistsSection })
    {
        label->setFont (Typography::font (TextStyle::subheadline, FontWeight::semibold));
        label->setBorderSize ({ 0, 0, 0, 0 });
        rows.addAndMakeVisible (*label);
    }

    addRow ("sidebar.allSongs", app::SidebarItem::forSection (LibrarySection::all)).icon = Icon::musicNoteHouse;
    addRow ("sidebar.favorites", app::SidebarItem::forSection (LibrarySection::favorites)).icon = Icon::star;
    addRow ("sidebar.recent", app::SidebarItem::forSection (LibrarySection::recent)).icon = Icon::clock;
    addRow ("sidebar.statistics", app::SidebarItem::statistics()).icon = Icon::chartBar;

    viewport.setViewedComponent (&rows, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (10);
    addAndMakeVisible (viewport);

    importButton.setComponentID ("sidebar.import");
    webButton.setComponentID ("sidebar.web");
    importButton.setIcon (Icon::squareAndArrowDown);
    webButton.setIcon (Icon::link);
    Theme::setStyle (importButton, Theme::prominentStyle);
    importButton.onClick = [this] {
        if (onImportAudio)
            onImportAudio();
    };
    webButton.onClick = [this] {
        if (onImportFromWeb)
            onImportFromWeb();
    };
    addAndMakeVisible (importButton);
    addAndMakeVisible (webButton);
    status.setComponentID ("sidebar.status");
    addAndMakeVisible (status);

    relabel();
    rebuildArtists();
    updateSelection();
    lookAndFeelChanged();
    app.addListener (this);
    gc::Localization::shared().addListener (this);
}

Sidebar::~Sidebar()
{
    gc::Localization::shared().removeListener (this);
    app.removeListener (this);
}

Sidebar::Row& Sidebar::addRow (const juce::String& id, app::SidebarItem item)
{
    auto row = std::make_unique<Row> (Icon::person, std::move (item));
    row->setComponentID (id);
    row->onClick = [this, raw = row.get()] { app.setSidebarSelection (raw->item); };
    rows.addAndMakeVisible (*row);
    auto& added = *row;
    (id.startsWith ("sidebar.artist.") ? artistRows : fixedRows).push_back (std::move (row));
    return added;
}

juce::StringArray Sidebar::artistNames() const
{
    juce::StringArray names;
    for (const auto& row : artistRows)
        names.add (row->getButtonText());
    return names;
}

void Sidebar::appControllerChanged()
{
    rebuildArtists();
    updateSelection();
}

void Sidebar::languageChanged()
{
    relabel();
    resized();
}

void Sidebar::relabel()
{
    librarySection.setText (gc::tr ("Library"), juce::dontSendNotification);
    studioSection.setText (gc::tr ("Studio"), juce::dontSendNotification);
    artistsSection.setText (gc::tr ("Artists"), juce::dontSendNotification);
    fixedRows[0]->setButtonText (gc::tr ("All Songs"));
    fixedRows[1]->setButtonText (gc::tr ("Favorites"));
    fixedRows[2]->setButtonText (gc::tr ("Recently Practiced"));
    fixedRows[3]->setButtonText (gc::tr ("Practice Statistics"));
    importButton.setButtonText (gc::tr ("Import Audio…"));
    webButton.setButtonText (gc::tr ("From the Web…"));
    webButton.setTooltip (gc::tr ("Download media you may use (needs yt-dlp and FFmpeg)"));
}

void Sidebar::rebuildArtists()
{
    const auto artists = LibraryQuery::artists (app.songs());
    if (artists == shownArtists)
        return;
    shownArtists = artists;
    for (auto& row : artistRows)
        rows.removeChildComponent (row.get());
    artistRows.clear();
    for (size_t i = 0; i < artists.size(); ++i)
    {
        auto& row = addRow ("sidebar.artist." + juce::String (static_cast<int> (i)), app::SidebarItem::forArtist (artists[i]));
        row.setButtonText (juce::String::fromUTF8 (artists[i].c_str()));
        row.setTooltip (row.getButtonText());
    }
    artistsSection.setVisible (! artists.empty());
    resized();
}

void Sidebar::updateSelection()
{
    const auto selected = app.sidebarSelection();
    for (auto* list : { &fixedRows, &artistRows })
        for (auto& row : *list)
            row->setToggleState (row->item == selected, juce::dontSendNotification);
}

void Sidebar::paint (juce::Graphics& g)
{
    g.fillAll (Theme::colour (*this, sidebarBackgroundColourId));
    g.setColour (Theme::colour (*this, separatorColourId));
    g.fillRect (getWidth() - 1, 0, 1, getHeight());
}

void Sidebar::mouseDown (const juce::MouseEvent& event) { handleToolbarMouseDown (*this, event); }

void Sidebar::mouseDoubleClick (const juce::MouseEvent& event) { handleToolbarDoubleClick (*this, event); }

void Sidebar::lookAndFeelChanged()
{
    for (auto* label : { &librarySection, &studioSection, &artistsSection })
        label->setColour (juce::Label::textColourId, Theme::colour (*this, tertiaryTextColourId).withMultipliedAlpha (1.2f));
}

void Sidebar::resized()
{
    auto bounds = getLocalBounds().withTrimmedRight (1);
    bounds.removeFromTop (Theme::toolbarHeight); // the window controls and the sidebar toggle
    // .safeAreaInset(edge: .bottom) { VStack(spacing: 10) { … }.padding(12) }
    auto footer = bounds.removeFromBottom (12 + 28 + 10 + 28 + 10 + 14 + 14).reduced (12, 0).withTrimmedTop (12).withTrimmedBottom (14);
    importButton.setBounds (footer.removeFromTop (28));
    footer.removeFromTop (10);
    webButton.setBounds (footer.removeFromTop (28));
    footer.removeFromTop (10);
    status.setBounds (footer.removeFromTop (14).withTrimmedLeft (-2));

    viewport.setBounds (bounds);
    const auto width = bounds.getWidth();
    int y = 0;
    const auto place = [&] (juce::Component& c, int h, int inset) {
        c.setBounds (rowInset + inset, y, width - 2 * rowInset - inset, h);
        y += h;
    };
    place (librarySection, sectionHeight, 4);
    y += 1;
    for (int i = 0; i < 3; ++i)
        place (*fixedRows[static_cast<size_t> (i)], rowHeight, 0);
    y += sectionGap;
    place (studioSection, sectionHeight, 4);
    y += 1;
    place (*fixedRows[3], rowHeight, 0);
    if (! artistRows.empty())
    {
        y += sectionGap;
        place (artistsSection, sectionHeight, 4);
        y += 1;
        for (auto& row : artistRows)
            place (*row, rowHeight, 0);
    }
    rows.setSize (width, y + 10);
}
} // namespace gc::gui
