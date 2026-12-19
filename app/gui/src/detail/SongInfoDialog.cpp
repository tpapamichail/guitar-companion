#include "gc/gui/Theme.h"
#include "gc/gui/Typography.h"
#include "gc/gui/detail/DetailViews.h"

namespace gc::gui
{
SongInfoDialog::SongInfoDialog (app::AppController& controller, const Song& edited) : app (controller), song (edited)
{
    setName ("SongInfoDialog");
    title.setFont (Typography::font (TextStyle::title2, FontWeight::semibold));
    path.setComponentID ("info.path");
    path.setFont (Typography::font (TextStyle::caption));
    path.setMinimumHorizontalScale (1.0f);
    path.setText (juce::String::fromUTF8 (song.originalPath.c_str()), juce::dontSendNotification);
    path.setTooltip (path.getText());
    const std::pair<juce::TextEditor*, const char*> fields[] = { { &titleField, "info.title" },
                                                                 { &artistField, "info.artist" },
                                                                 { &albumField, "info.album" } };
    for (auto [field, id] : fields)
    {
        field->setComponentID (id);
        field->setFont (Typography::font (TextStyle::body));
        field->setIndents (5, 3);
        field->onTextChange = [this] { update(); };
        field->onReturnKey = [this] {
            if (save.isEnabled())
                save.onClick();
        };
        field->onEscapeKey = [this] { cancel.onClick(); };
        addAndMakeVisible (*field);
    }
    titleField.setText (juce::String::fromUTF8 (song.title.c_str()), false);
    artistField.setText (juce::String::fromUTF8 (song.artist.c_str()), false);
    albumField.setText (juce::String::fromUTF8 (song.album.c_str()), false);

    for (auto* label : { &title, &titleLabel, &artistLabel, &albumLabel })
        addAndMakeVisible (*label);
    for (auto* label : { &titleLabel, &artistLabel, &albumLabel })
    {
        label->setFont (Typography::font (TextStyle::body));
        label->setJustificationType (juce::Justification::centredRight);
    }
    path.setVisible (! song.originalPath.empty());
    addChildComponent (path);

    cancel.setComponentID ("info.cancel");
    save.setComponentID ("info.save");
    Theme::setStyle (save, Theme::prominentStyle);
    cancel.onClick = [this] { app.setEditingInfoID (std::nullopt); };
    save.onClick = [this] {
        if (titleField.getText().trim().isEmpty())
            return;
        const auto titleText = titleField.getText().toStdString(), artistText = artistField.getText().toStdString(),
                   albumText = albumField.getText().toStdString();
        app.updateInfo (song, titleText, artistText, albumText);
        app.setEditingInfoID (std::nullopt);
    };
    addAndMakeVisible (cancel);
    addAndMakeVisible (save);

    relabel();
    lookAndFeelChanged();
    update();
    gc::Localization::shared().addListener (this);
    setSize (440, path.isVisible() ? 228 : 198);
}

SongInfoDialog::~SongInfoDialog() { gc::Localization::shared().removeListener (this); }

void SongInfoDialog::languageChanged() { relabel(); }

void SongInfoDialog::relabel()
{
    title.setText (gc::tr ("Song Info"), juce::dontSendNotification);
    titleLabel.setText (gc::tr ("Title"), juce::dontSendNotification);
    artistLabel.setText (gc::tr ("Artist"), juce::dontSendNotification);
    albumLabel.setText (gc::tr ("Album"), juce::dontSendNotification);
    titleField.setTitle (gc::tr ("Title")); // Swift TextField labels
    artistField.setTitle (gc::tr ("Artist"));
    albumField.setTitle (gc::tr ("Album"));
    cancel.setButtonText (gc::tr ("Cancel"));
    save.setButtonText (gc::tr ("Save"));
}

void SongInfoDialog::update() { save.setEnabled (titleField.getText().trim().isNotEmpty()); }

void SongInfoDialog::paint (juce::Graphics& g)
{
    g.setColour (Theme::colour (*this, panelBackgroundColourId));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), Theme::corner);
}

void SongInfoDialog::lookAndFeelChanged()
{
    for (auto* label : { &title, &titleLabel, &artistLabel, &albumLabel })
        label->setColour (juce::Label::textColourId, Theme::colour (*this, primaryTextColourId));
    path.setColour (juce::Label::textColourId, Theme::colour (*this, secondaryTextColourId));
    // Typed text keeps the colour it was inserted with; re-colour it for the new theme.
    for (auto* field : { &titleField, &artistField, &albumField })
        field->applyColourToAllText (Theme::colour (*this, primaryTextColourId), false);
}

void SongInfoDialog::resized()
{
    // VStack(alignment: .leading, spacing: 16) { title; Form; path; buttons }.padding(22)
    auto bounds = getLocalBounds().reduced (22);
    title.setBounds (bounds.removeFromTop (20));
    bounds.removeFromTop (16);
    for (auto [label, field] : { std::pair<juce::Label*, juce::TextEditor*> { &titleLabel, &titleField },
                                 { &artistLabel, &artistField },
                                 { &albumLabel, &albumField } })
    {
        auto row = bounds.removeFromTop (22);
        label->setBounds (row.removeFromLeft (60));
        row.removeFromLeft (8);
        field->setBounds (row);
        bounds.removeFromTop (7);
    }
    bounds.removeFromTop (16 - 7);
    if (path.isVisible())
    {
        path.setBounds (bounds.removeFromTop (14));
        bounds.removeFromTop (16);
    }
    auto buttons = bounds.removeFromBottom (22);
    const auto width = [] (const juce::Button& b) {
        return juce::GlyphArrangement::getStringWidthInt (Typography::font (TextStyle::body), b.getButtonText()) + 24;
    };
    save.setBounds (buttons.removeFromRight (width (save)));
    buttons.removeFromRight (8);
    cancel.setBounds (buttons.removeFromRight (width (cancel)));
}
} // namespace gc::gui
