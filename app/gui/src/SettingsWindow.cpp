#include "gc/gui/SettingsWindow.h"

#include "gc/gui/Theme.h"

#include <iterator>

namespace gc::gui
{
namespace
{
using Language = gc::persist::LanguageSettings::Language;
using Mode = gc::persist::AppearanceSettings::Mode;

constexpr Language languages[] = { Language::automatic, Language::greek, Language::english };
constexpr Mode modes[] = { Mode::system, Mode::light, Mode::dark };
constexpr const char* modeIds[] = { "appearance.system", "appearance.light", "appearance.dark" };
constexpr int rowHeight = 44;
constexpr int width = 520;
} // namespace

SettingsComponent::SettingsComponent (gc::persist::LanguageSettings& languageSettings,
                                      gc::persist::AppearanceSettings& appearanceSettings,
                                      gc::Localization& strings)
    : language (languageSettings), appearance (appearanceSettings), localization (strings)
{
    languageLabel.setComponentID ("languageLabel");
    appearanceLabel.setComponentID ("appearanceLabel");
    languageBox.setComponentID ("language");
    privacyTitle.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    privacyText.setFont (juce::FontOptions (12.5f));
    privacyText.setJustificationType (juce::Justification::topLeft);
    for (auto* label : { &languageLabel, &appearanceLabel, &privacyTitle, &privacyText })
        addAndMakeVisible (*label);

    languageBox.onChange = [this] {
        const auto index = languageBox.getSelectedItemIndex();
        if (index >= 0 && index < (int) std::size (languages) && languages[index] != language.selection())
            language.setSelection (languages[index]); // relabels through the Localization listener
    };
    addAndMakeVisible (languageBox);

    for (size_t i = 0; i < appearanceButtons.size(); ++i)
    {
        auto& button = appearanceButtons[i];
        button.setComponentID (modeIds[i]);
        button.setRadioGroupId (2);
        button.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0)
                                  | (i + 1 < appearanceButtons.size() ? juce::Button::ConnectedOnRight : 0));
        button.onClick = [this, i] {
            appearance.setSelection (modes[i]);
            appearanceButtons[i].setToggleState (true, juce::dontSendNotification);
        };
        button.setToggleState (appearance.selection() == modes[i], juce::dontSendNotification);
        addAndMakeVisible (button);
    }

    relabel();
    lookAndFeelChanged();
    localization.addListener (this);
    setSize (width, 2 * rowHeight + 150);
}

SettingsComponent::~SettingsComponent() { localization.removeListener (this); }

juce::String SettingsComponent::tr (const char* key) const
{
    return localization.translate (juce::String::fromUTF8 (key));
}

void SettingsComponent::languageChanged() { relabel(); }

void SettingsComponent::relabel()
{
    languageLabel.setText (tr ("App language"), juce::dontSendNotification);
    appearanceLabel.setText (tr ("Appearance"), juce::dontSendNotification);
    privacyTitle.setText (tr ("Privacy"), juce::dontSendNotification);
    privacyText.setText (tr ("All audio processing happens on this computer. No analytics or telemetry are "
                             "collected. Network access is used for model downloads, web imports and optional "
                             "lyrics searches on LRCLIB."),
                         juce::dontSendNotification);

    languageBox.clear (juce::dontSendNotification);
    languageBox.addItem (tr ("Automatic (system language)"), 1);
    languageBox.addItem (juce::String::fromUTF8 ("Ελληνικά"), 2); // names in their own language
    languageBox.addItem ("English", 3);
    for (int i = 0; i < (int) std::size (languages); ++i)
        if (languages[i] == language.selection())
            languageBox.setSelectedItemIndex (i, juce::dontSendNotification);

    appearanceButtons[0].setButtonText (tr ("System"));
    appearanceButtons[1].setButtonText (tr ("Light"));
    appearanceButtons[2].setButtonText (tr ("Dark"));
}

void SettingsComponent::paint (juce::Graphics& g)
{
    g.fillAll (Theme::colour (*this, windowBackgroundColourId));
    // Grouped form sections.
    for (auto section : { languageLabel.getBounds().getUnion (appearanceLabel.getBounds()),
                          privacyTitle.getBounds().getUnion (privacyText.getBounds()) })
    {
        const auto box = section.withLeft (16).withRight (getWidth() - 16).expanded (0, 6).toFloat();
        g.setColour (Theme::colour (*this, panelBackgroundColourId));
        g.fillRoundedRectangle (box, Theme::corner);
        g.setColour (Theme::colour (*this, separatorColourId));
        g.drawRoundedRectangle (box, Theme::corner, 1.0f);
    }
    g.setColour (Theme::colour (*this, separatorColourId));
    g.fillRect (28, languageLabel.getBottom(), getWidth() - 56, 1);
}

void SettingsComponent::lookAndFeelChanged()
{
    privacyText.setColour (juce::Label::textColourId, Theme::colour (*this, secondaryTextColourId));
}

void SettingsComponent::resized()
{
    auto area = getLocalBounds().reduced (28, 22);
    auto row = area.removeFromTop (rowHeight);
    languageLabel.setBounds (row.removeFromLeft (200));
    languageBox.setBounds (row.removeFromRight (230).withSizeKeepingCentre (230, 26));
    row = area.removeFromTop (rowHeight);
    appearanceLabel.setBounds (row.removeFromLeft (200));
    auto segments = row.removeFromRight (230).withSizeKeepingCentre (230, 26);
    const auto segmentWidth = segments.getWidth() / (int) appearanceButtons.size();
    for (auto& button : appearanceButtons)
        button.setBounds (segments.removeFromLeft (segmentWidth));

    area.removeFromTop (28);
    privacyTitle.setBounds (area.removeFromTop (22));
    privacyText.setBounds (area.removeFromTop (56));
}

//==============================================================================
SettingsWindow::SettingsWindow (gc::persist::LanguageSettings& languageSettings,
                                gc::persist::AppearanceSettings& appearanceSettings,
                                std::function<void()> onClose)
    : DocumentWindow (gc::tr ("Settings"),
                      juce::LookAndFeel::getDefaultLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId),
                      DocumentWindow::closeButton),
      onCloseRequested (std::move (onClose))
{
    setUsingNativeTitleBar (true);
    setContentOwned (new SettingsComponent (languageSettings, appearanceSettings), true);
    setResizable (false, false);
    gc::Localization::shared().addListener (this);
    centreWithSize (getWidth(), getHeight());
}

SettingsWindow::~SettingsWindow() { gc::Localization::shared().removeListener (this); }

void SettingsWindow::closeButtonPressed()
{
    if (onCloseRequested)
        onCloseRequested();
}

void SettingsWindow::lookAndFeelChanged()
{
    DocumentWindow::lookAndFeelChanged();
    setBackgroundColour (Theme::colour (*this, windowBackgroundColourId));
}

void SettingsWindow::languageChanged() { setName (gc::tr ("Settings")); }
} // namespace gc::gui
