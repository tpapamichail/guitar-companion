#include "gc/gui/Theme.h"
#include "gc/gui/Typography.h"
#include "gc/gui/detail/DetailViews.h"
#include "gc/gui/focus/FocusMode.h"
#include "gc/gui/practice/PracticeWidgets.h"
#include "gc/library/TimeFormatting.h"

#include <map>

namespace gc::gui
{
namespace
{
    constexpr int padding = 18;
    constexpr int spacing = 14;
    const char* const slotOrder[] = { "practice", "mixer", "takes" };

    juce::String str (const std::string& text) { return juce::String::fromUTF8 (text.c_str()); }

    /** The star toggle of the header (Swift: star / star.fill, yellow when on). */
    class StarButton final : public juce::Button
    {
    public:
        StarButton() : juce::Button ("favorite") {}

        void paintButton (juce::Graphics& g, bool over, bool) override
        {
            juce::Path star;
            star.addStar (getLocalBounds().toFloat().getCentre(), 5, 4.2f, 9.0f, 0.0f);
            if (getToggleState())
            {
                g.setColour (juce::Colour (0xffffc400));
                g.fillPath (star);
            }
            else
            {
                g.setColour (Theme::colour (*this, secondaryTextColourId).withMultipliedAlpha (over ? 1.0f : 0.8f));
                g.strokePath (star, juce::PathStrokeType (1.3f, juce::PathStrokeType::curved));
            }
        }
    };
} // namespace

/** The scrolled content: header row and body components, laid out top to bottom. */
class SongDetail::Content final : public juce::Component, private juce::ComponentListener
{
public:
    Content (SongDetail& owner, app::AppController& controller, const Uuid& songID) : detail (owner), focus (controller, songID)
    {
        favorite.setComponentID ("detail.favorite");
        focus.setComponentID ("detail.focus");
        // "ellipsis.circle" with the chevron of .menuStyle(.borderlessButton).
        options.setTint (accentColourId);
        options.setGlyphSize (15.0f);
        options.setMenuIndicator (practice::IconButton::MenuIndicator::chevron);
        title.setFont (Typography::font (TextStyle::title2, FontWeight::semibold));
        subtitle.setFont (Typography::font (TextStyle::body));
        title.setBorderSize ({});
        subtitle.setBorderSize ({});
        for (auto* c : std::initializer_list<juce::Component*> { &artwork, &title, &subtitle, &favorite, &options })
            addAndMakeVisible (c);
        addChildComponent (focus);
    }

    ~Content() override
    {
        for (auto* c : bodyComponents())
            c->removeComponentListener (this);
    }

    std::vector<juce::Component*> bodyComponents() const
    {
        std::vector<juce::Component*> list;
        if (setup)
            list.push_back (setup.get());
        if (progress)
            list.push_back (progress.get());
        for (auto* name : slotOrder)
            if (auto found = slots.find (name); found != slots.end())
                list.push_back (found->second.get());
        return list;
    }

    void watch (juce::Component& c) { c.addComponentListener (this); }

    void clearBody()
    {
        for (auto* c : bodyComponents())
            c->removeComponentListener (this);
        setup.reset();
        progress.reset();
        slots.clear();
    }

    void componentMovedOrResized (juce::Component&, bool, bool wasResized) override
    {
        if (wasResized && ! layingOut)
            detail.layoutContent();
    }

    SongDetail& detail;
    ArtworkComponent artwork;
    juce::Label title, subtitle;
    StarButton favorite;
    std::unique_ptr<ExportMenu> exportMenu;
    practice::IconButton options { "detail.options", practice::glyphs::ellipsisCircle };
    FocusModeButton focus; // WP16's toggle: hides itself unless the song is loaded or focus mode is on
    std::unique_ptr<SeparationSetup> setup;
    std::unique_ptr<SeparationProgress> progress;
    std::map<juce::String, std::unique_ptr<juce::Component>> slots;
    bool layingOut = false;
};

SongDetail::SongDetail (app::AppController& controller, Dialogs& dialogsToUse, const ViewSlots& viewSlots, Uuid songID)
    : app (controller), dialogs (dialogsToUse), slots (viewSlots), song (songID), content (std::make_unique<Content> (*this, controller, songID))
{
    setName ("SongDetail");
    content->favorite.onClick = [this] {
        if (const auto s = app.song (song))
            app.toggleFavorite (*s);
    };
    content->options.onClick = [this] {
        optionsMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&content->options),
                                     [safe = juce::Component::SafePointer<SongDetail> (this)] (int result) {
                                         if (safe != nullptr)
                                             safe->performOption (result);
                                     });
    };

    scroller.setViewedComponent (content.get(), false);
    scroller.setScrollBarsShown (true, false);
    scroller.setScrollBarThickness (10);
    addAndMakeVisible (scroller);

    lastJobSong = app.job() ? std::optional<Uuid> (app.job()->songID) : std::nullopt;
    relabel();
    lookAndFeelChanged();
    app.addListener (this);
    gc::Localization::shared().addListener (this);
    update();
}

SongDetail::~SongDetail()
{
    gc::Localization::shared().removeListener (this);
    app.removeListener (this);
    content->clearBody();
}

void SongDetail::setReseparating (bool on)
{
    if (reseparating == on)
        return;
    reseparating = on;
    rebuildBody();
}

juce::PopupMenu SongDetail::optionsMenu() const
{
    juce::PopupMenu menu;
    const auto s = app.song (song);
    if (! s)
        return menu;
    menu.addItem (1, gc::tr ("Edit Info…"));
    if (s->hasStems() && ! app.job())
        menu.addItem (2, gc::tr ("Separate Again…"), true, reseparating);
    menu.addSeparator();
    menu.addItem (3, juce::String (s->sampleRate / 1000.0, 1) + " kHz", false);
    if (s->separation)
        menu.addItem (4, str (s->separation->modelName), false);
    return menu;
}

void SongDetail::performOption (int menuResult)
{
    if (menuResult == 1)
        app.setEditingInfoID (song);
    else if (menuResult == 2)
        setReseparating (! reseparating);
}

juce::Component* SongDetail::slot (const juce::String& name) const
{
    const auto found = content->slots.find (name);
    return found == content->slots.end() ? nullptr : found->second.get();
}

void SongDetail::appControllerChanged() { update(); }

void SongDetail::languageChanged()
{
    relabel();
    update();
}

void SongDetail::relabel()
{
    content->options.setTooltip (gc::tr ("Song options"));
    content->options.setTitle (gc::tr ("Song options")); // Swift accessibilityLabel
}

void SongDetail::update()
{
    const auto s = app.song (song);
    if (! s)
        return;

    // A separation of this song starting ends "Separate Again" and focus mode.
    const auto jobSong = app.job() ? std::optional<Uuid> (app.job()->songID) : std::nullopt;
    if (jobSong != lastJobSong)
    {
        lastJobSong = jobSong;
        if (jobSong == song)
        {
            reseparating = false;
            if (app.focusMode())
                app.setFocusMode (false);
        }
    }

    auto& c = *content;
    if (const auto file = app.artworkFile (*s))
        c.artwork.setImageFile (*file);
    else
        c.artwork.setImage ({});
    c.title.setText (str (s->title), juce::dontSendNotification);
    c.title.setTooltip (str (s->title));
    juce::StringArray parts;
    parts.add (s->artist.empty() ? gc::tr ("Unknown Artist") : str (s->artist));
    if (! s->album.empty())
        parts.add (str (s->album));
    parts.add (juce::String (TimeFormatting::clock (s->durationSeconds)));
    c.subtitle.setText (parts.joinIntoString (juce::String::fromUTF8 (" · ")), juce::dontSendNotification);
    c.favorite.setToggleState (s->isFavorite, juce::dontSendNotification);
    c.favorite.setTooltip (s->isFavorite ? gc::tr ("Remove from Favorites") : gc::tr ("Add to Favorites"));
    c.favorite.setTitle (c.favorite.getTooltip()); // Swift accessibilityLabel

    const auto showExport = s->hasStems() && ! app.job();
    if (showExport && c.exportMenu == nullptr)
    {
        c.exportMenu = std::make_unique<ExportMenu> (app, dialogs, song);
        c.exportMenu->setComponentID ("detail.export");
        c.addAndMakeVisible (*c.exportMenu);
    }
    else if (! showExport)
    {
        c.exportMenu.reset();
    }

    const auto loaded = app.loadedSongID() == song;
    c.focus.setVisible (showsFocusToggle (app, song)); // before the layout, whatever the listener order

    Body body = Body::none;
    if (app.job() && app.job()->songID == song)
        body = Body::progress;
    else if (s->hasStems() && loaded)
        body = Body::practice;
    else if (! s->hasStems())
        body = Body::setup;
    if (body != currentBody)
    {
        currentBody = body;
        rebuildBody();
    }
    else
    {
        layoutContent();
    }
}

void SongDetail::rebuildBody()
{
    auto& c = *content;
    c.clearBody();
    switch (currentBody)
    {
        case Body::none: break;
        case Body::progress:
            c.progress = std::make_unique<SeparationProgress> (app);
            c.progress->setComponentID ("detail.progress");
            break;
        case Body::setup:
            c.setup = std::make_unique<SeparationSetup> (app, song);
            c.setup->setComponentID ("detail.setup");
            break;
        case Body::practice:
            if (reseparating)
            {
                c.setup = std::make_unique<SeparationSetup> (app, song, [this] { setReseparating (false); });
                c.setup->setComponentID ("detail.setup");
            }
            c.slots["practice"] = makeSlot (slots.practice, app, song, "practice", 260);
            c.slots["mixer"] = makeSlot (slots.mixer, app, song, "mixer", 220);
            c.slots["takes"] = makeSlot (slots.takes, app, song, "takes", 120);
            break;
    }
    for (auto* component : c.bodyComponents())
    {
        c.addAndMakeVisible (component);
        c.watch (*component);
    }
    layoutContent();
}

void SongDetail::layoutContent()
{
    auto& c = *content;
    if (c.layingOut)
        return;
    const juce::ScopedValueSetter<bool> guard (c.layingOut, true);
    const auto s = app.song (song);
    const auto viewWidth = juce::jmax (300, scroller.getMaximumVisibleWidth());
    const auto limit = FocusMetrics::of (app).detailMaxWidth;
    const auto width = juce::jmin (viewWidth - 2 * padding, limit);
    const auto x = (viewWidth - width) / 2;
    int y = padding;

    // Header.
    const auto art = s && s->hasStems() ? 54 : 76;
    c.artwork.setBounds (x, y, art, art);
    auto right = x + width;
    // Swift HStack(spacing: 12) of regular-size controls (24 pt).
    const auto place = [&] (juce::Component& component, int w) {
        if (! component.isVisible())
            return;
        component.setBounds (right - w, y + (art - 24) / 2, w, 24);
        right -= w + 12;
    };
    if (c.focus.isVisible())
        place (c.focus, c.focus.preferredWidth());
    place (c.options, c.options.idealWidth());
    if (c.exportMenu != nullptr)
        place (*c.exportMenu, c.exportMenu->getWidth());
    place (c.favorite, 20);
    // Title (title2 semibold) over the secondary line, 3 pt apart, centred on the artwork.
    const auto textX = x + art + 12;
    const auto titleHeight = juce::roundToInt (c.title.getFont().getHeight()) + 1;
    const auto subtitleHeight = juce::roundToInt (c.subtitle.getFont().getHeight()) + 1;
    const auto textTop = y + (art - titleHeight - 3 - subtitleHeight) / 2;
    c.title.setBounds (textX, textTop, juce::jmax (40, right - textX), titleHeight);
    c.subtitle.setBounds (textX, textTop + titleHeight + 3, juce::jmax (40, right - textX), subtitleHeight);
    y += art + spacing;

    for (auto* component : c.bodyComponents())
    {
        if (auto* setup = dynamic_cast<SeparationSetup*> (component))
        {
            setup->setTopLeftPosition (x, y);
            setup->layoutFor (width);
        }
        else
        {
            component->setBounds (x, y, width, component->getHeight());
        }
        y += component->getHeight() + spacing;
    }
    c.setSize (viewWidth, y - spacing + padding);
}

void SongDetail::lookAndFeelChanged()
{
    content->title.setColour (juce::Label::textColourId, Theme::colour (*this, primaryTextColourId));
    content->subtitle.setColour (juce::Label::textColourId, Theme::colour (*this, secondaryTextColourId));
}

void SongDetail::resized()
{
    scroller.setBounds (getLocalBounds());
    layoutContent();
}
} // namespace gc::gui
