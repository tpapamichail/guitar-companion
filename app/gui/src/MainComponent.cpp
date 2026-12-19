#include "gc/gui/MainComponent.h"

#include "gc/gui/Theme.h"

namespace gc::gui
{
namespace
{
constexpr int sidebarRowHeight = 30;

int textWidth (const juce::Font& font, const juce::String& text)
{
    return juce::GlyphArrangement::getStringWidthInt (font, text);
}
} // namespace

MainComponent::MainComponent()
{
    setName ("MainComponent");

    for (auto* label : { &librarySection, &studioSection })
    {
        label->setFont (juce::FontOptions (11.5f, juce::Font::bold));
        addAndMakeVisible (*label);
    }

    const std::pair<juce::TextButton*, const char*> sidebarItems[] = {
        { &allSongs, "sidebar.allSongs" },
        { &favorites, "sidebar.favorites" },
        { &recent, "sidebar.recent" },
        { &statistics, "sidebar.statistics" },
    };
    for (auto [button, id] : sidebarItems)
    {
        button->setComponentID (id);
        Theme::setStyle (*button, Theme::sidebarStyle);
        button->setRadioGroupId (1);
        button->setClickingTogglesState (true);
        addAndMakeVisible (*button);
    }
    allSongs.setToggleState (true, juce::dontSendNotification);

    sidebarImport.setComponentID ("sidebar.import");
    sidebarWeb.setComponentID ("sidebar.web");
    importButton.setComponentID ("import");
    webButton.setComponentID ("importWeb");
    Theme::setStyle (sidebarImport, Theme::prominentStyle);
    Theme::setStyle (importButton, Theme::prominentStyle);
    for (auto* button : { &sidebarImport, &importButton })
        button->onClick = [this] {
            if (onImportAudio)
                onImportAudio();
        };
    for (auto* button : { &sidebarWeb, &webButton })
        button->onClick = [this] {
            if (onImportFromWeb)
                onImportFromWeb();
        };
    for (auto* button : { &sidebarImport, &sidebarWeb, &importButton, &webButton })
        addAndMakeVisible (*button);

    emptyTitle.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    emptyTitle.setJustificationType (juce::Justification::centred);
    emptyText.setFont (juce::FontOptions (14.0f));
    emptyText.setJustificationType (juce::Justification::centredTop);
    emptyText.setMinimumHorizontalScale (1.0f); // wrap instead of squeezing
    addAndMakeVisible (emptyTitle);
    addAndMakeVisible (emptyText);

    relabel();
    lookAndFeelChanged();
    gc::Localization::shared().addListener (this);
    setSize (defaultWidth, defaultHeight);
}

MainComponent::~MainComponent() { gc::Localization::shared().removeListener (this); }

void MainComponent::languageChanged()
{
    relabel();
    resized();
}

void MainComponent::relabel()
{
    librarySection.setText (gc::tr ("Library"), juce::dontSendNotification);
    studioSection.setText (gc::tr ("Studio"), juce::dontSendNotification);
    allSongs.setButtonText (gc::tr ("All Songs"));
    favorites.setButtonText (gc::tr ("Favorites"));
    recent.setButtonText (gc::tr ("Recently Practiced"));
    statistics.setButtonText (gc::tr ("Practice Statistics"));
    sidebarImport.setButtonText (gc::tr ("Import Audio…"));
    sidebarWeb.setButtonText (gc::tr ("From the Web…"));
    sidebarWeb.setTooltip (gc::tr ("Download media you may use (needs yt-dlp and FFmpeg)"));
    importButton.setButtonText (gc::tr ("Import Audio…"));
    webButton.setButtonText (gc::tr ("Import from Web Address…"));
    emptyTitle.setText (gc::tr ("Guitar Companion"), juce::dontSendNotification);
    emptyText.setText (gc::tr ("Import a song, remove the instruments you want to play, and practice along with "
                               "the original recording."),
                       juce::dontSendNotification);
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (Theme::colour (*this, windowBackgroundColourId));

    const auto sidebar = getLocalBounds().removeFromLeft (sidebarWidth);
    g.setColour (Theme::colour (*this, sidebarBackgroundColourId));
    g.fillRect (sidebar);
    g.setColour (Theme::colour (*this, separatorColourId));
    g.fillRect (sidebar.getRight() - 1, 0, 1, getHeight());

    // ContentUnavailableView's large symbol above the empty-library title.
    g.setColour (Theme::colour (*this, secondaryTextColourId));
    const auto title = emptyTitle.getBounds().toFloat();
    g.fillPath (Theme::guitarGlyph ({ title.getCentreX() - 28.0f, title.getY() - 72.0f, 56.0f, 60.0f }));
}

void MainComponent::lookAndFeelChanged()
{
    for (auto* label : { &librarySection, &studioSection, &emptyText })
        label->setColour (juce::Label::textColourId, Theme::colour (*this, secondaryTextColourId));
    emptyTitle.setColour (juce::Label::textColourId, Theme::colour (*this, primaryTextColourId));
}

void MainComponent::resized()
{
    auto bounds = getLocalBounds();
    auto sidebar = bounds.removeFromLeft (sidebarWidth).reduced (10, 12);

    auto footer = sidebar.removeFromBottom (2 * 34 + 8);
    sidebarImport.setBounds (footer.removeFromTop (34));
    footer.removeFromTop (8);
    sidebarWeb.setBounds (footer.removeFromTop (34));

    librarySection.setBounds (sidebar.removeFromTop (22).withTrimmedLeft (4));
    for (auto* item : { &allSongs, &favorites, &recent })
        item->setBounds (sidebar.removeFromTop (sidebarRowHeight));
    sidebar.removeFromTop (14);
    studioSection.setBounds (sidebar.removeFromTop (22).withTrimmedLeft (4));
    statistics.setBounds (sidebar.removeFromTop (sidebarRowHeight));

    // Empty library, centred in the content area.
    auto content = bounds.reduced (40);
    auto column = content.withSizeKeepingCentre (juce::jmin (460, content.getWidth()), 200);
    column.removeFromTop (60); // room for the symbol drawn in paint
    emptyTitle.setBounds (column.removeFromTop (32));
    emptyText.setBounds (column.removeFromTop (48));
    column.removeFromTop (12);
    auto buttons = column.removeFromTop (30);
    const auto importWidth = juce::jmax (140, textWidth (emptyText.getFont(), importButton.getButtonText()) + 40);
    const auto webWidth = juce::jmax (200, textWidth (emptyText.getFont(), webButton.getButtonText()) + 40);
    buttons = buttons.withSizeKeepingCentre (importWidth + 10 + webWidth, buttons.getHeight());
    importButton.setBounds (buttons.removeFromLeft (importWidth));
    buttons.removeFromLeft (10);
    webButton.setBounds (buttons);
}
} // namespace gc::gui
