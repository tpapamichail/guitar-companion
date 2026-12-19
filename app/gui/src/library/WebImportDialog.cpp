#include "gc/gui/Theme.h"
#include "gc/gui/library/RootComponent.h"
#include "gc/import/URLDownloader.h"

namespace gc::gui
{
namespace
{
    constexpr int dialogWidth = 480;

    bool isValidAddress (const juce::String& text)
    {
        try
        {
            URLDownloader::validate (text.toStdString());
            return true;
        }
        catch (const std::exception&)
        {
            return false;
        }
    }
} // namespace

WebImportDialog::WebImportDialog (app::AppController& controller) : app (controller)
{
    setName ("WebImportDialog");
    title.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    for (auto* label : { &missingTools, &caption, &downloading })
    {
        label->setFont (juce::FontOptions (label == &caption ? 11.5f : 13.0f));
        label->setJustificationType (juce::Justification::topLeft);
        label->setMinimumHorizontalScale (1.0f);
    }
    missingTools.setComponentID ("web.missingTools");
    address.setComponentID ("web.address");
    address.setFont (juce::FontOptions (13.0f));
    address.setIndents (8, 7);
    address.onTextChange = [this] { update(); };
    address.onReturnKey = [this] {
        if (canImport())
            import.onClick();
    };
    permission.setComponentID ("web.permission");
    permission.onClick = [this] { update(); };
    cancel.setComponentID ("web.cancel");
    cancel.onClick = [this] {
        app.cancelWebImport();
        app.setURLImportPresented (false);
    };
    import.setComponentID ("web.import");
    Theme::setStyle (import, Theme::prominentStyle);
    import.onClick = [this] {
        if (canImport())
            app.importFromWeb (address.getText().trim().toStdString(), DownloadPermission::confirmedByUser);
    };
    for (auto* child : std::initializer_list<juce::Component*> { &title, &missingTools, &address, &permission, &caption,
                                                                 &downloading, &cancel, &import })
        addAndMakeVisible (child);

    wasInProgress = app.urlImportInProgress();
    relabel();
    lookAndFeelChanged();
    app.addListener (this);
    gc::Localization::shared().addListener (this);
    update();
    setSize (dialogWidth, 300);
}

WebImportDialog::~WebImportDialog()
{
    gc::Localization::shared().removeListener (this);
    app.removeListener (this);
}

bool WebImportDialog::canImport() const
{
    return app.ytDlp().has_value() && permission.getToggleState() && ! app.urlImportInProgress()
           && isValidAddress (address.getText());
}

void WebImportDialog::appControllerChanged()
{
    const auto inProgress = app.urlImportInProgress();
    const auto finished = wasInProgress && ! inProgress;
    wasInProgress = inProgress;
    if (finished && ! app.alert().has_value() && app.isURLImportPresented())
    {
        app.setURLImportPresented (false); // the root closes the sheet (and destroys this)
        return;
    }
    update();
}

void WebImportDialog::languageChanged()
{
    relabel();
    resized();
}

void WebImportDialog::relabel()
{
    title.setText (gc::tr ("Import from Web Address"), juce::dontSendNotification);
    missingTools.setText (gc::tr ("This optional feature needs yt-dlp and FFmpeg. Install them with Homebrew (brew install "
                                  "yt-dlp ffmpeg) and open this window again."),
                          juce::dontSendNotification);
    address.setTextToShowWhenEmpty (gc::tr ("https://…"), Theme::colour (*this, secondaryTextColourId));
    permission.setButtonText (gc::tr ("I own this recording or have the rights holder's permission to download it."));
    caption.setText (gc::tr ("Only freely accessible media can be downloaded: no logins, paywalls or copy protection are "
                             "bypassed. The audio is imported into your library and the download is deleted."),
                     juce::dontSendNotification);
    downloading.setText (gc::tr ("Downloading…"), juce::dontSendNotification);
    cancel.setButtonText (gc::tr ("Cancel"));
    import.setButtonText (gc::tr ("Import"));
}

void WebImportDialog::update()
{
    const auto tools = app.ytDlp().has_value();
    const auto inProgress = app.urlImportInProgress();
    missingTools.setVisible (! tools);
    address.setEnabled (tools && ! inProgress);
    permission.setEnabled (tools);
    downloading.setVisible (inProgress);
    import.setEnabled (canImport());
    resized();
}

void WebImportDialog::paint (juce::Graphics& g)
{
    g.setColour (Theme::colour (*this, panelBackgroundColourId));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), Theme::corner);
}

void WebImportDialog::lookAndFeelChanged()
{
    title.setColour (juce::Label::textColourId, Theme::colour (*this, primaryTextColourId));
    for (auto* label : { &missingTools, &caption, &downloading })
        label->setColour (juce::Label::textColourId, Theme::colour (*this, secondaryTextColourId));
    permission.setColour (juce::ToggleButton::textColourId, Theme::colour (*this, primaryTextColourId));
    relabel();
}

void WebImportDialog::resized()
{
    auto bounds = getLocalBounds().reduced (22);
    const auto heightFor = [&] (juce::Label& label, int width) {
        juce::AttributedString text;
        text.append (label.getText(), label.getFont());
        juce::TextLayout layout;
        layout.createLayout (text, static_cast<float> (width));
        return static_cast<int> (std::ceil (layout.getHeight())) + 4;
    };
    title.setBounds (bounds.removeFromTop (30));
    bounds.removeFromTop (12);
    if (missingTools.isVisible())
    {
        missingTools.setBounds (bounds.removeFromTop (heightFor (missingTools, bounds.getWidth() - 8)));
        bounds.removeFromTop (12);
    }
    address.setBounds (bounds.removeFromTop (28));
    bounds.removeFromTop (12);
    permission.setBounds (bounds.removeFromTop (40));
    bounds.removeFromTop (8);
    caption.setBounds (bounds.removeFromTop (heightFor (caption, bounds.getWidth() - 8)));
    bounds.removeFromTop (14);
    auto buttons = bounds.removeFromTop (30);
    import.setBounds (buttons.removeFromRight (100));
    buttons.removeFromRight (10);
    cancel.setBounds (buttons.removeFromRight (100));
    downloading.setBounds (buttons.withTrimmedRight (10));

    const auto wanted = buttons.getBottom() + 22;
    if (wanted != getHeight() && getWidth() > 0)
        setSize (getWidth(), wanted);
}
} // namespace gc::gui
