#include "gc/gui/Theme.h"
#include "gc/gui/Typography.h"
#include "gc/gui/library/LibraryViews.h"

namespace gc::gui
{
EmptyLibrary::EmptyLibrary()
{
    setName ("EmptyLibrary");
    title.setFont (Typography::font (TextStyle::title3, FontWeight::bold));
    title.setBorderSize ({});
    title.setJustificationType (juce::Justification::centred);
    text.setFont (Typography::font (TextStyle::title3));
    text.setBorderSize ({});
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
    drawIcon (g, Icon::guitars, juce::Rectangle<float> (46.0f, 46.0f).withCentre ({ area.getCentreX(), area.getY() - 28.0f }), 2.2f);
}

void EmptyLibrary::lookAndFeelChanged()
{
    // ContentUnavailableView: title and description in the secondary label colour.
    text.setColour (juce::Label::textColourId, Theme::colour (*this, secondaryTextColourId));
    title.setColour (juce::Label::textColourId, Theme::colour (*this, secondaryTextColourId));
}

void EmptyLibrary::resized()
{
    // Symbol 36, title, two description lines (20 pt), then the buttons
    // (.controlSize(.regular)), the block centred in the detail column.
    const auto width = juce::jmin (360, getWidth() - 40);
    const auto textHeight = fittedLabelHeight (text, width);
    const auto blockHeight = 36 + 28 + 20 + 5 + textHeight + 16 + 22;
    auto column = juce::Rectangle<int> ((getWidth() - width) / 2, (getHeight() - blockHeight) / 2, width, blockHeight);
    column.removeFromTop (36 + 28);
    title.setBounds (column.removeFromTop (20));
    column.removeFromTop (5);
    text.setBounds (column.removeFromTop (textHeight));
    column.removeFromTop (16);
    auto buttons = column.removeFromTop (22);
    const auto font = Typography::font (TextStyle::body);
    const auto importWidth = juce::GlyphArrangement::getStringWidthInt (font, importButton.getButtonText()) + 28;
    const auto webWidth = juce::GlyphArrangement::getStringWidthInt (font, webButton.getButtonText()) + 28;
    const auto total = juce::jmin (importWidth + 8 + webWidth, getWidth() - 20);
    buttons = juce::Rectangle<int> ((getWidth() - total) / 2, buttons.getY(), total, buttons.getHeight());
    importButton.setBounds (buttons.removeFromLeft (importWidth * total / (importWidth + 8 + webWidth)));
    buttons.removeFromLeft (8);
    webButton.setBounds (buttons);
}
} // namespace gc::gui
