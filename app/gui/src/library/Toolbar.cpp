#include "gc/gui/Theme.h"
#include "gc/gui/library/LibraryViews.h"
#include "gc/gui/platform/WindowChrome.h"

namespace gc::gui
{
ToolbarIconButton::ToolbarIconButton (const juce::String& componentID, Icon iconToShow, bool withMenuChevron)
    : juce::Button (componentID), icon (iconToShow), chevron (withMenuChevron)
{
    setComponentID (componentID);
    setWantsKeyboardFocus (false);
}

void ToolbarIconButton::setIcon (Icon newIcon)
{
    icon = newIcon;
    repaint();
}

void ToolbarIconButton::setTinted (bool shouldBeTinted)
{
    tinted = shouldBeTinted;
    repaint();
}

void ToolbarIconButton::paintButton (juce::Graphics& g, bool isMouseOver, bool isButtonDown)
{
    const auto bounds = getLocalBounds().toFloat();
    if (isButtonDown || isMouseOver || getToggleState())
    {
        g.setColour (Theme::colour (*this, primaryTextColourId).withAlpha (isButtonDown ? 0.14f : 0.07f));
        g.fillRoundedRectangle (bounds, 6.0f);
    }
    // Toolbar symbols: the label colour at 17 pt, regular weight.
    const auto colour = tinted ? Theme::colour (*this, accentColourId) : Theme::colour (*this, secondaryTextColourId);
    g.setColour (colour.withMultipliedAlpha (isEnabled() ? 1.0f : 0.4f));
    auto area = bounds.reduced (4.0f, 0.0f);
    if (chevron)
    {
        const auto chevronArea = area.removeFromRight (11.0f).withSizeKeepingCentre (9.0f, 9.0f);
        drawIcon (g, Icon::chevronDown, chevronArea, 1.4f);
        area.removeFromRight (1.0f);
    }
    const auto side = juce::jmin (20.0f, area.getHeight() - 6.0f, area.getWidth());
    drawIcon (g, icon, area.withSizeKeepingCentre (side, side), 1.35f);
}

bool handleToolbarMouseDown (juce::Component& component, const juce::MouseEvent& event)
{
    if (event.getEventRelativeTo (&component).y >= Theme::toolbarHeight || ! event.mods.isLeftButtonDown())
        return false;
    return platform::beginWindowDrag (component);
}

bool handleToolbarDoubleClick (juce::Component& component, const juce::MouseEvent& event)
{
    if (event.getEventRelativeTo (&component).y >= Theme::toolbarHeight)
        return false;
    platform::titleBarDoubleClicked (component);
    return true;
}
} // namespace gc::gui

namespace gc::gui
{
void SymbolButton::setIcon (Icon newIcon)
{
    icon = newIcon;
    repaint();
}

void SymbolButton::paintButton (juce::Graphics& g, bool isMouseOver, bool isButtonDown)
{
    auto& laf = getLookAndFeel();
    laf.drawButtonBackground (g, *this, findColour (getToggleState() ? buttonOnColourId : buttonColourId), isMouseOver,
                              isButtonDown);
    if (! icon)
    {
        laf.drawButtonText (g, *this, isMouseOver, isButtonDown);
        return;
    }
    const auto prominent = getProperties()[Theme::styleProperty].toString() == Theme::prominentStyle;
    const auto colour = (prominent ? Theme::colour (*this, onAccentTextColourId) : Theme::colour (*this, primaryTextColourId))
                            .withMultipliedAlpha (isEnabled() ? 1.0f : 0.45f);
    const auto font = laf.getTextButtonFont (*this, getHeight());
    const auto iconSize = 16.0f;
    const auto gap = 7.0f;
    const auto textWidth = juce::jmin ((float) getWidth() - 24.0f - iconSize - gap,
                                       juce::GlyphArrangement::getStringWidth (font, getButtonText()));
    const auto total = iconSize + gap + textWidth;
    auto x = ((float) getWidth() - total) * 0.5f;
    g.setColour (colour);
    drawIcon (g, *icon, { x, ((float) getHeight() - iconSize) * 0.5f, iconSize, iconSize }, 1.25f);
    x += iconSize + gap;
    g.setFont (font);
    g.drawText (getButtonText(), juce::Rectangle<float> (x, 0.0f, textWidth + 2.0f, (float) getHeight()),
                juce::Justification::centredLeft, true);
}
} // namespace gc::gui
