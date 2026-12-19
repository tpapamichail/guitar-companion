#include "gc/gui/practice/LoopControls.h"
#include "gc/gui/Typography.h"

#include "gc/gui/practice/PracticeFormat.h"
#include "gc/gui/practice/SavedLoops.h"
#include "gc/support/Localization.h"

namespace gc::gui
{
namespace
{
constexpr int spacing = 8;
constexpr int markWidth = 30;
juce::Font calloutFont() { return Typography::font (TextStyle::callout); }
} // namespace

LoopControls::LoopControls (app::AppController& controller)
    : app (controller),
      save ("loopSave", practice::glyphs::bookmark),
      clear ("loopClear", practice::glyphs::clear),
      saved ("savedLoops", practice::glyphs::repeat)
{
    setComponentID ("loopControls");
    markA.setComponentID ("loopA");
    markB.setComponentID ("loopB");
    markA.onClick = [this] { app.markLoopStart(); };
    markB.onClick = [this] { app.markLoopEnd(); };
    save.onClick = [this] { app.saveCurrentLoop(); };
    clear.onClick = [this] { app.setLoop (std::nullopt); };
    saved.onClick = [this] { showSavedLoops(); };
    for (auto* button : { &save, &clear, &saved })
    {
        button->setBordered (true);
        button->setFont (calloutFont());
        addChildComponent (*button);
    }
    addAndMakeVisible (markA);
    addAndMakeVisible (markB);
    refresh();
}

LoopControls::~LoopControls()
{
    if (callOut != nullptr)
        callOut->dismiss();
}

SavedLoops* LoopControls::savedLoopsPopup() const { return popup.getComponent(); }

void LoopControls::refresh()
{
    markA.setButtonText (gc::tr ("A"));
    markB.setButtonText (gc::tr ("B"));
    markA.setTooltip (gc::tr ("Set loop start at the playhead ( [ )"));
    markB.setTooltip (gc::tr ("Set loop end at the playhead ( ] )"));
    save.setTooltip (gc::tr ("Save loop"));
    clear.setTooltip (gc::tr ("Clear loop"));
    saved.setTooltip (gc::tr ("Saved Loops"));
    saved.setTitle (gc::tr ("Saved Loops"));

    const auto& loop = app.loop();
    status = loop ? practice::loopRangeText (*loop) : gc::tr ("Drag to loop");
    save.setVisible (loop.has_value());
    clear.setVisible (loop.has_value());

    const auto& id = app.loadedSongID();
    const auto song = id ? app.song (*id) : std::nullopt;
    const auto count = song ? song->loops.size() : 0;
    saved.setVisible (count > 0);
    saved.setText (juce::String (static_cast<int> (count)));
    if (popup != nullptr)
    {
        popup->refresh();
        if (count == 0 && callOut != nullptr)
            callOut->dismiss();
    }
    resized();
    repaint();
}

int LoopControls::idealWidth() const
{
    auto width = markWidth * 2 + spacing + spacing + practice::textWidth (calloutFont(), status);
    for (const auto* button : { &save, &clear, &saved })
        if (button->isVisible())
            width += spacing + button->idealWidth();
    return width;
}

void LoopControls::resized()
{
    auto bounds = getLocalBounds();
    markA.setBounds (bounds.removeFromLeft (markWidth));
    bounds.removeFromLeft (spacing);
    markB.setBounds (bounds.removeFromLeft (markWidth));
    bounds.removeFromLeft (spacing);
    statusArea = bounds.removeFromLeft (practice::textWidth (calloutFont(), status));
    for (auto* button : { &save, &clear, &saved })
        if (button->isVisible())
        {
            bounds.removeFromLeft (spacing);
            button->setBounds (bounds.removeFromLeft (button->idealWidth()));
        }
}

void LoopControls::paint (juce::Graphics& g)
{
    g.setFont (calloutFont());
    g.setColour (Theme::colour (*this, app.loop() ? inkColourId : secondaryTextColourId));
    g.drawText (status, statusArea.withWidth (statusArea.getWidth() + 2), juce::Justification::centredLeft, false);
}

void LoopControls::showSavedLoops()
{
    if (callOut != nullptr)
    {
        callOut->dismiss();
        return;
    }
    auto content = std::make_unique<SavedLoops> (app);
    content->setSize (380, juce::jmin (320, content->preferredHeight() + 24));
    auto viewport = std::make_unique<juce::Viewport>();
    popup = content.get();
    viewport->setViewedComponent (content.release(), true);
    viewport->setScrollBarsShown (true, false);
    viewport->setSize (380 + 24, juce::jmin (320, popup->getHeight()) + 24);
    popup->setTopLeftPosition (12, 12);
    callOut = &juce::CallOutBox::launchAsynchronously (std::move (viewport), saved.getScreenBounds(), nullptr);
}
} // namespace gc::gui
