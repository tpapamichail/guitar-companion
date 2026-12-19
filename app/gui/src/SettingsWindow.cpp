#include "gc/gui/SettingsWindow.h"

#include "gc/gui/Theme.h"

#include <iterator>

namespace gc::gui
{
namespace
{
/** Scrolls the settings when they are taller than `maximumHeight`; the
    content's height follows its sections. */
class ScrollingSettings final : public juce::Component, private juce::ComponentListener
{
public:
    static constexpr int maximumHeight = 720;

    explicit ScrollingSettings (SettingsContext context) : settings (std::move (context))
    {
        setComponentID ("settingsScroll");
        viewport.setScrollBarsShown (true, false);
        viewport.setViewedComponent (&settings, false);
        addAndMakeVisible (viewport);
        settings.addComponentListener (this);
        setSize (settings.getWidth(), std::min (settings.getHeight(), maximumHeight));
    }

    ~ScrollingSettings() override { settings.removeComponentListener (this); }

    void resized() override
    {
        viewport.setBounds (getLocalBounds());
        settings.setSize (viewport.getMaximumVisibleWidth(), settings.preferredHeight());
    }

    void componentMovedOrResized (juce::Component&, bool, bool wasResized) override
    {
        if (wasResized && getHeight() < std::min (settings.getHeight(), maximumHeight))
            setSize (getWidth(), std::min (settings.getHeight(), maximumHeight));
    }

    SettingsComponent settings;
    juce::Viewport viewport;
};
} // namespace

SettingsWindow::SettingsWindow (SettingsContext context, std::function<void()> onClose)
    : DocumentWindow (gc::tr ("Settings"),
                      juce::LookAndFeel::getDefaultLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId),
                      DocumentWindow::closeButton),
      onCloseRequested (std::move (onClose))
{
    setUsingNativeTitleBar (true);
    setContentOwned (new ScrollingSettings (std::move (context)), true);
    setResizable (false, false);
    gc::Localization::shared().addListener (this);
    centreWithSize (getWidth(), getHeight());
}

SettingsWindow::SettingsWindow (gc::persist::LanguageSettings& languageSettings,
                                gc::persist::AppearanceSettings& appearanceSettings,
                                std::function<void()> onClose)
    : SettingsWindow (SettingsContext { languageSettings, appearanceSettings, nullptr, nullptr, {} }, std::move (onClose))
{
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
