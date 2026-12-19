#include "gc/gui/detail/ViewSlots.h"
#include "gc/gui/Typography.h"

#include "gc/gui/Theme.h"

namespace gc::gui
{
SlotPlaceholder::SlotPlaceholder (const juce::String& name, int height) : slotName (name)
{
    setName (name);
    setInterceptsMouseClicks (false, false);
    setSize (100, height);
}

void SlotPlaceholder::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (Theme::colour (*this, panelBackgroundColourId).withAlpha (0.5f));
    g.fillRoundedRectangle (bounds, Theme::corner);
    juce::Path outline;
    outline.addRoundedRectangle (bounds, Theme::corner);
    juce::Path dashed;
    const float dashes[] = { 6.0f, 4.0f };
    juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, dashes, 2);
    g.setColour (Theme::colour (*this, separatorColourId));
    g.fillPath (dashed);
    g.setColour (Theme::colour (*this, secondaryTextColourId));
    g.setFont (Typography::font (TextStyle::caption));
    g.drawText (slotName, getLocalBounds(), juce::Justification::centred);
}

namespace
{
    std::unique_ptr<juce::Component> named (std::unique_ptr<juce::Component> component, const juce::String& name, int height)
    {
        if (component == nullptr)
            return std::make_unique<SlotPlaceholder> (name, height);
        if (component->getName().isEmpty())
            component->setName (name);
        return component;
    }
} // namespace

std::unique_ptr<juce::Component> makeSlot (const ViewSlots::SongView& factory, app::AppController& app,
                                           const Uuid& songID, const juce::String& name, int placeholderHeight)
{
    return named (factory ? factory (app, songID) : nullptr, name, placeholderHeight);
}

std::unique_ptr<juce::Component> makeSlot (const ViewSlots::AppView& factory, app::AppController& app,
                                           const juce::String& name, int placeholderHeight)
{
    return named (factory ? factory (app) : nullptr, name, placeholderHeight);
}
} // namespace gc::gui
