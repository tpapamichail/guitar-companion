#include "gc/gui/Theme.h"
#include "gc/gui/library/LibraryViews.h"

namespace gc::gui
{
namespace
{
    constexpr int rowHeight = 28;
    constexpr int sectionHeight = 24;

    enum class Icon
    {
        allSongs,
        favorites,
        recent,
        statistics,
        artist
    };

    /** Simple line icons standing in for the SF Symbols of the Swift sidebar. */
    void drawIcon (juce::Graphics& g, Icon icon, juce::Rectangle<float> r)
    {
        juce::Path p;
        const juce::PathStrokeType stroke (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        switch (icon)
        {
            case Icon::allSongs: // music note
                p.addEllipse (r.getX() + r.getWidth() * 0.12f, r.getBottom() - r.getHeight() * 0.38f, r.getWidth() * 0.42f,
                              r.getHeight() * 0.32f);
                g.fillPath (p);
                p.clear();
                p.startNewSubPath (r.getX() + r.getWidth() * 0.52f, r.getBottom() - r.getHeight() * 0.24f);
                p.lineTo (r.getX() + r.getWidth() * 0.52f, r.getY() + r.getHeight() * 0.06f);
                p.lineTo (r.getRight() - r.getWidth() * 0.08f, r.getY() + r.getHeight() * 0.22f);
                g.strokePath (p, stroke);
                return;
            case Icon::favorites:
                p.addStar (r.getCentre(), 5, r.getWidth() * 0.22f, r.getWidth() * 0.5f, 0.0f);
                g.strokePath (p, stroke);
                return;
            case Icon::recent:
                p.addEllipse (r.reduced (1.0f));
                p.startNewSubPath (r.getCentreX(), r.getY() + r.getHeight() * 0.25f);
                p.lineTo (r.getCentreX(), r.getCentreY());
                p.lineTo (r.getCentreX() + r.getWidth() * 0.22f, r.getCentreY() + r.getHeight() * 0.12f);
                g.strokePath (p, stroke);
                return;
            case Icon::statistics:
                for (int i = 0; i < 3; ++i)
                {
                    const auto h = r.getHeight() * (0.4f + 0.3f * static_cast<float> (i == 1) + 0.15f * static_cast<float> (i == 2));
                    g.fillRoundedRectangle (r.getX() + r.getWidth() * (0.05f + 0.34f * static_cast<float> (i)),
                                            r.getBottom() - h, r.getWidth() * 0.22f, h, 1.0f);
                }
                return;
            case Icon::artist:
                p.addEllipse (r.getCentreX() - r.getWidth() * 0.2f, r.getY() + 1.0f, r.getWidth() * 0.4f, r.getWidth() * 0.4f);
                p.addCentredArc (r.getCentreX(), r.getBottom(), r.getWidth() * 0.42f, r.getHeight() * 0.42f, 0.0f,
                                 -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
                g.strokePath (p, stroke);
                return;
        }
    }
} // namespace

/** A sidebar row: icon and label, highlighted when its item is selected. */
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
        const auto dark = Theme::colour (*this, windowBackgroundColourId).getBrightness() < 0.5f;
        if (getToggleState())
        {
            g.setColour (Theme::colour (*this, accentColourId).withAlpha (dark ? 0.35f : 0.22f));
            g.fillRoundedRectangle (bounds, 6.0f);
        }
        else if (over || down)
        {
            g.setColour (Theme::colour (*this, primaryTextColourId).withAlpha (0.06f));
            g.fillRoundedRectangle (bounds, 6.0f);
        }
        g.setColour (Theme::colour (*this, getToggleState() ? inkColourId : accentColourId));
        drawIcon (g, icon, { 8.0f, bounds.getCentreY() - 7.0f, 14.0f, 14.0f });
        g.setColour (Theme::colour (*this, primaryTextColourId));
        g.setFont (juce::FontOptions (13.0f));
        g.drawText (getButtonText(), getLocalBounds().withTrimmedLeft (30).withTrimmedRight (6), juce::Justification::centredLeft,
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
        label->setFont (juce::FontOptions (11.5f, juce::Font::bold));
        rows.addAndMakeVisible (*label);
    }

    addRow ("sidebar.allSongs", app::SidebarItem::forSection (LibrarySection::all)).icon = Icon::allSongs;
    addRow ("sidebar.favorites", app::SidebarItem::forSection (LibrarySection::favorites)).icon = Icon::favorites;
    addRow ("sidebar.recent", app::SidebarItem::forSection (LibrarySection::recent)).icon = Icon::recent;
    addRow ("sidebar.statistics", app::SidebarItem::statistics()).icon = Icon::statistics;

    viewport.setViewedComponent (&rows, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (8);
    addAndMakeVisible (viewport);

    importButton.setComponentID ("sidebar.import");
    webButton.setComponentID ("sidebar.web");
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
    auto row = std::make_unique<Row> (Icon::artist, std::move (item));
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

void Sidebar::lookAndFeelChanged()
{
    for (auto* label : { &librarySection, &studioSection, &artistsSection })
        label->setColour (juce::Label::textColourId, Theme::colour (*this, secondaryTextColourId));
}

void Sidebar::resized()
{
    auto bounds = getLocalBounds().withTrimmedRight (1);
    auto footer = bounds.removeFromBottom (12 + 34 + 10 + 34 + 10 + 20 + 12).reduced (12, 12);
    importButton.setBounds (footer.removeFromTop (34));
    footer.removeFromTop (10);
    webButton.setBounds (footer.removeFromTop (34));
    footer.removeFromTop (10);
    status.setBounds (footer.removeFromTop (20));

    viewport.setBounds (bounds);
    const auto width = bounds.getWidth() - (viewport.canScrollVertically() ? viewport.getScrollBarThickness() : 0);
    int y = 10;
    const auto place = [&] (juce::Component& c, int h, int inset) {
        c.setBounds (10 + inset, y, width - 20 - inset, h);
        y += h;
    };
    place (librarySection, sectionHeight, 4);
    for (int i = 0; i < 3; ++i)
        place (*fixedRows[static_cast<size_t> (i)], rowHeight, 0);
    y += 12;
    place (studioSection, sectionHeight, 4);
    place (*fixedRows[3], rowHeight, 0);
    if (! artistRows.empty())
    {
        y += 12;
        place (artistsSection, sectionHeight, 4);
        for (auto& row : artistRows)
            place (*row, rowHeight, 0);
    }
    rows.setSize (width, y + 10);
}
} // namespace gc::gui
