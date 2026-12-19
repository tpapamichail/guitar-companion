#include "gc/gui/Theme.h"
#include "gc/gui/library/LibraryViews.h"

namespace gc::gui
{
EmptyLibrary::EmptyLibrary()
{
    setName ("EmptyLibrary");
    title.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    title.setJustificationType (juce::Justification::centred);
    text.setFont (juce::FontOptions (14.0f));
    text.setJustificationType (juce::Justification::centredTop);
    text.setMinimumHorizontalScale (1.0f); // wrap instead of squeezing
    addAndMakeVisible (title);
    addAndMakeVisible (text);

    importButton.setComponentID ("import");
    webButton.setComponentID ("importWeb");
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

    relabel();
    lookAndFeelChanged();
    gc::Localization::shared().addListener (this);
}

EmptyLibrary::~EmptyLibrary() { gc::Localization::shared().removeListener (this); }

void EmptyLibrary::languageChanged()
{
    relabel();
    resized();
}

void EmptyLibrary::relabel()
{
    title.setText (gc::tr ("Guitar Companion"), juce::dontSendNotification);
    text.setText (gc::tr ("Import a song, remove the instruments you want to play, and practice along with the original "
                          "recording."),
                  juce::dontSendNotification);
    importButton.setButtonText (gc::tr ("Import Audio…"));
    webButton.setButtonText (gc::tr ("Import from Web Address…"));
}

void EmptyLibrary::paint (juce::Graphics& g)
{
    // ContentUnavailableView's large symbol above the title.
    g.setColour (Theme::colour (*this, secondaryTextColourId));
    const auto area = title.getBounds().toFloat();
    g.fillPath (Theme::guitarGlyph ({ area.getCentreX() - 28.0f, area.getY() - 72.0f, 56.0f, 60.0f }));
}

void EmptyLibrary::lookAndFeelChanged()
{
    text.setColour (juce::Label::textColourId, Theme::colour (*this, secondaryTextColourId));
    title.setColour (juce::Label::textColourId, Theme::colour (*this, primaryTextColourId));
}

void EmptyLibrary::resized()
{
    auto content = getLocalBounds().reduced (30);
    auto column = content.withSizeKeepingCentre (juce::jmin (460, content.getWidth()), 200);
    column.removeFromTop (60); // room for the symbol drawn in paint
    title.setBounds (column.removeFromTop (32));
    text.setBounds (column.removeFromTop (48));
    column.removeFromTop (12);
    auto buttons = column.removeFromTop (30);
    const auto font = text.getFont();
    const auto importWidth = juce::jmax (140, juce::GlyphArrangement::getStringWidthInt (font, importButton.getButtonText()) + 40);
    const auto webWidth = juce::jmax (200, juce::GlyphArrangement::getStringWidthInt (font, webButton.getButtonText()) + 40);
    const auto total = juce::jmin (importWidth + 10 + webWidth, getWidth() - 20);
    buttons = buttons.withSizeKeepingCentre (total, buttons.getHeight());
    importButton.setBounds (buttons.removeFromLeft (importWidth * total / (importWidth + 10 + webWidth)));
    buttons.removeFromLeft (10);
    webButton.setBounds (buttons);
}
} // namespace gc::gui
