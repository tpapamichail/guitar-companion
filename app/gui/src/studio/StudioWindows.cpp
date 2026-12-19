#include "gc/gui/studio/StudioWindows.h"

#include "gc/gui/Theme.h"

namespace gc::gui
{
namespace
{
constexpr int defaultWidth = 400, defaultHeight = 780, minimumWidth = 380, minimumHeight = 560;
} // namespace

/** The panel in a vertical scroll view; the panel takes the view's width. */
class GuitarWindow::Content final : public juce::Component
{
public:
    explicit Content (app::StudioController& studio) : panel (studio)
    {
        setComponentID ("guitarWindowContent");
        viewport.setScrollBarsShown (true, false);
        viewport.setViewedComponent (&panel, false);
        addAndMakeVisible (viewport);
    }

    void resized() override
    {
        viewport.setBounds (getLocalBounds());
        const auto width = viewport.getMaximumVisibleWidth();
        panel.setSize (width, panel.preferredHeight());
        // A short window gets the scroll bar: lay out again for the narrower width.
        if (viewport.getMaximumVisibleWidth() != width)
            panel.setSize (viewport.getMaximumVisibleWidth(), panel.preferredHeight());
    }

    void paint (juce::Graphics& g) override { g.fillAll (Theme::colour (*this, windowBackgroundColourId)); }

    GuitarPanel panel;
    juce::Viewport viewport;
};

GuitarWindow::GuitarWindow (app::StudioController& studio, std::function<void()> onClose)
    : DocumentWindow (gc::tr ("Guitar"),
                      juce::LookAndFeel::getDefaultLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId),
                      DocumentWindow::closeButton | DocumentWindow::minimiseButton),
      onCloseRequested (std::move (onClose))
{
    setUsingNativeTitleBar (true);
    auto* content = new Content (studio);
    guitarPanel = &content->panel;
    content->setSize (defaultWidth, defaultHeight);
    setContentOwned (content, true);
    setResizable (true, false);
    setResizeLimits (minimumWidth, minimumHeight, 10000, 10000);
    gc::Localization::shared().addListener (this);
    centreWithSize (getWidth(), getHeight());
}

GuitarWindow::~GuitarWindow() { gc::Localization::shared().removeListener (this); }

void GuitarWindow::closeButtonPressed()
{
    if (onCloseRequested)
        onCloseRequested();
}

void GuitarWindow::lookAndFeelChanged()
{
    DocumentWindow::lookAndFeelChanged();
    setBackgroundColour (Theme::colour (*this, windowBackgroundColourId));
}

void GuitarWindow::languageChanged() { setName (gc::tr ("Guitar")); }

//==============================================================================
PluginEditorWindow::PluginEditorWindow (juce::AudioPluginInstance& instance, std::function<void()> onClose)
    : DocumentWindow (instance.getName(),
                      juce::LookAndFeel::getDefaultLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId),
                      DocumentWindow::closeButton),
      onCloseRequested (std::move (onClose))
{
    setUsingNativeTitleBar (true);
    juce::AudioProcessorEditor* editor = instance.hasEditor() ? instance.createEditorAndMakeActive() : nullptr;
    if (editor == nullptr)
        editor = new juce::GenericAudioProcessorEditor (instance);
    setContentOwned (editor, true);
    setResizable (editor->isResizable(), false);
    centreWithSize (getWidth(), getHeight());
}

PluginEditorWindow::~PluginEditorWindow() { clearContentComponent(); }

void PluginEditorWindow::closeButtonPressed()
{
    if (onCloseRequested)
        onCloseRequested();
}

juce::AudioProcessorEditor* PluginEditorWindow::editor() const
{
    return dynamic_cast<juce::AudioProcessorEditor*> (getContentComponent());
}
} // namespace gc::gui
