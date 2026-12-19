#include "gc/gui/GcLookAndFeel.h"

namespace gc::gui
{
namespace
{
constexpr float controlCorner = 6.0f;
} // namespace

GcLookAndFeel::GcLookAndFeel() { setPalette (Palette::light()); }

void GcLookAndFeel::setPalette (const Palette& p)
{
    currentPalette = p;

    setColourScheme ({ p.window, p.panel, p.panel, p.separator, p.text, p.control, p.onAccent, p.accent, p.text });

    const std::pair<int, juce::Colour> colours[] = {
        { windowBackgroundColourId, p.window },
        { sidebarBackgroundColourId, p.sidebar },
        { panelBackgroundColourId, p.panel },
        { controlBackgroundColourId, p.control },
        { primaryTextColourId, p.text },
        { secondaryTextColourId, p.secondaryText },
        { separatorColourId, p.separator },
        { accentColourId, p.accent },
        { inkColourId, p.ink },
        { onAccentTextColourId, p.onAccent },
        { toolbarBackgroundColourId, p.toolbar },
        { contentBackgroundColourId, p.content },
        { selectionColourId, p.selection },
        { selectionUnfocusedColourId, p.selectionUnfocused },
        { sidebarSelectionColourId, p.sidebarSelection },
        { tertiaryTextColourId, p.tertiaryText },
        { controlBorderColourId, p.controlBorder },
        { linkColourId, p.link },

        { juce::ResizableWindow::backgroundColourId, p.window },
        { juce::DocumentWindow::textColourId, p.text },
        { juce::Label::textColourId, p.text },
        { juce::Label::backgroundColourId, juce::Colours::transparentBlack },
        { juce::TextButton::buttonColourId, p.control },
        { juce::TextButton::buttonOnColourId, p.accent },
        { juce::TextButton::textColourOffId, p.text },
        { juce::TextButton::textColourOnId, p.onAccent },
        { juce::ToggleButton::textColourId, p.text },
        { juce::ToggleButton::tickColourId, p.accent },
        { juce::ToggleButton::tickDisabledColourId, p.secondaryText },
        { juce::ComboBox::backgroundColourId, p.control },
        { juce::ComboBox::textColourId, p.text },
        { juce::ComboBox::outlineColourId, p.separator },
        { juce::ComboBox::arrowColourId, p.secondaryText },
        { juce::ComboBox::focusedOutlineColourId, p.accent },
        { juce::PopupMenu::backgroundColourId, p.panel },
        { juce::PopupMenu::textColourId, p.text },
        { juce::PopupMenu::headerTextColourId, p.secondaryText },
        { juce::PopupMenu::highlightedBackgroundColourId, p.accent },
        { juce::PopupMenu::highlightedTextColourId, p.onAccent },
        { juce::TextEditor::backgroundColourId, p.panel },
        { juce::TextEditor::textColourId, p.text },
        { juce::TextEditor::outlineColourId, p.separator },
        { juce::TextEditor::focusedOutlineColourId, p.accent },
        { juce::TextEditor::highlightColourId, p.accent.withAlpha (0.35f) },
        { juce::TextEditor::highlightedTextColourId, p.text },
        { juce::CaretComponent::caretColourId, p.accent },
        { juce::ListBox::backgroundColourId, juce::Colours::transparentBlack },
        { juce::ListBox::textColourId, p.text },
        { juce::ListBox::outlineColourId, p.separator },
        { juce::ScrollBar::thumbColourId, p.secondaryText.withAlpha (0.5f) },
        { juce::Slider::backgroundColourId, p.control },
        { juce::Slider::trackColourId, p.accent },
        { juce::Slider::thumbColourId, p.isDark ? juce::Colour (0xffd8d8dc) : juce::Colours::white },
        { juce::Slider::textBoxTextColourId, p.text },
        { juce::Slider::textBoxBackgroundColourId, p.panel },
        { juce::Slider::textBoxOutlineColourId, p.separator },
        { juce::AlertWindow::backgroundColourId, p.panel },
        { juce::AlertWindow::textColourId, p.text },
        { juce::AlertWindow::outlineColourId, p.separator },
        { juce::TooltipWindow::backgroundColourId, p.panel },
        { juce::TooltipWindow::textColourId, p.text },
        { juce::TooltipWindow::outlineColourId, p.separator },
        { juce::GroupComponent::outlineColourId, p.separator },
        { juce::GroupComponent::textColourId, p.secondaryText },
    };
    for (const auto& [id, colour] : colours)
        setColour (id, colour);
}

namespace
{
juce::String styleOf (const juce::Component& component)
{
    return component.getProperties()[Theme::styleProperty].toString();
}
} // namespace

void GcLookAndFeel::drawButtonBackground (juce::Graphics& g,
                                          juce::Button& button,
                                          const juce::Colour& backgroundColour,
                                          bool isMouseOverButton,
                                          bool isButtonDown)
{
    const auto style = styleOf (button);
    const auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);

    if (style == Theme::sidebarStyle)
    {
        // Flat rows; the selected one gets a tinted capsule like the macOS sidebar.
        if (button.getToggleState())
            g.setColour (findColour (accentColourId).withAlpha (currentPalette.isDark ? 0.35f : 0.22f));
        else if (isMouseOverButton)
            g.setColour (findColour (primaryTextColourId).withAlpha (0.06f));
        else
            return;
        g.fillRoundedRectangle (bounds.reduced (2.0f, 1.0f), controlCorner);
        return;
    }

    auto fill = style == Theme::prominentStyle ? findColour (accentColourId) : backgroundColour;
    fill = fill.withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f);
    if (isButtonDown)
        fill = fill.contrasting (0.12f);
    else if (isMouseOverButton)
        fill = fill.contrasting (0.05f);

    // Segmented controls join their neighbours with square inner corners.
    const auto left = ! (button.isConnectedOnLeft());
    const auto right = ! (button.isConnectedOnRight());
    juce::Path shape;
    shape.addRoundedRectangle (bounds.getX(), bounds.getY(), bounds.getWidth(), bounds.getHeight(),
                               controlCorner, controlCorner, left, right, left, right);
    g.setColour (fill);
    g.fillPath (shape);

    if (style != Theme::prominentStyle && ! button.getToggleState())
    {
        g.setColour (findColour (separatorColourId));
        g.strokePath (shape, juce::PathStrokeType (1.0f));
    }
}

void GcLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool, bool)
{
    const auto style = styleOf (button);
    const auto font = getTextButtonFont (button, button.getHeight());
    g.setFont (font);

    juce::Colour colour;
    if (style == Theme::prominentStyle)
        colour = findColour (onAccentTextColourId);
    else if (style == Theme::sidebarStyle)
        colour = findColour (primaryTextColourId);
    else
        colour = button.findColour (button.getToggleState() ? juce::TextButton::textColourOnId
                                                            : juce::TextButton::textColourOffId);
    g.setColour (colour.withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f));

    if (style == Theme::sidebarStyle)
    {
        g.drawFittedText (button.getButtonText(), button.getLocalBounds().reduced (12, 0),
                          juce::Justification::centredLeft, 1);
        return;
    }
    g.drawFittedText (button.getButtonText(), button.getLocalBounds().reduced (8, 2),
                      juce::Justification::centred, 2);
}

juce::Font GcLookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return juce::FontOptions (juce::jmin (14.0f, (float) buttonHeight * 0.5f));
}

void GcLookAndFeel::drawComboBox (juce::Graphics& g,
                                  int width,
                                  int height,
                                  bool,
                                  int,
                                  int,
                                  int,
                                  int,
                                  juce::ComboBox& box)
{
    const auto bounds = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f);
    g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle (bounds, controlCorner);
    g.setColour (box.findColour (box.hasKeyboardFocus (true) ? juce::ComboBox::focusedOutlineColourId
                                                             : juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle (bounds, controlCorner, 1.0f);

    // A chevron like the SwiftUI menu picker.
    const auto arrowZone = juce::Rectangle<float> ((float) width - 22.0f, 0.0f, 14.0f, (float) height);
    juce::Path chevron;
    const auto centre = arrowZone.getCentre();
    chevron.startNewSubPath (centre.x - 4.0f, centre.y - 2.0f);
    chevron.lineTo (centre.x, centre.y + 2.5f);
    chevron.lineTo (centre.x + 4.0f, centre.y - 2.0f);
    g.setColour (box.findColour (juce::ComboBox::arrowColourId).withAlpha (box.isEnabled() ? 1.0f : 0.4f));
    g.strokePath (chevron, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::Font GcLookAndFeel::getComboBoxFont (juce::ComboBox& box)
{
    return juce::FontOptions (juce::jmin (14.0f, (float) box.getHeight() * 0.55f));
}

juce::Font GcLookAndFeel::getPopupMenuFont() { return juce::FontOptions (14.0f); }

void GcLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    g.fillAll (findColour (juce::PopupMenu::backgroundColourId));
    g.setColour (findColour (separatorColourId));
    g.drawRect (0, 0, width, height);
}

void GcLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                                      float minSliderPos, float maxSliderPos, juce::Slider::SliderStyle style,
                                      juce::Slider& slider)
{
    if (slider.isBar() || slider.isTwoValue() || slider.isThreeValue())
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, minSliderPos, maxSliderPos, style, slider);
        return;
    }

    const auto horizontal = slider.isHorizontal();
    const auto trackWidth = 4.0f;
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height);
    const juce::Point<float> start = horizontal ? juce::Point<float> ((float) x, bounds.getCentreY())
                                                : juce::Point<float> (bounds.getCentreX(), (float) (y + height));
    const juce::Point<float> end = horizontal ? juce::Point<float> ((float) (x + width), bounds.getCentreY())
                                              : juce::Point<float> (bounds.getCentreX(), (float) y);
    const juce::Point<float> thumb = horizontal ? juce::Point<float> (sliderPos, bounds.getCentreY())
                                                : juce::Point<float> (bounds.getCentreX(), sliderPos);
    const auto alpha = slider.isEnabled() ? 1.0f : 0.5f;

    juce::Path track;
    track.startNewSubPath (start);
    track.lineTo (end);
    const juce::PathStrokeType stroke (trackWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    g.setColour (currentPalette.isDark ? currentPalette.text.withAlpha (0.22f * alpha)
                                       : currentPalette.text.withAlpha (0.14f * alpha));
    g.strokePath (track, stroke);

    juce::Path value;
    value.startNewSubPath (start);
    value.lineTo (thumb);
    g.setColour (slider.findColour (juce::Slider::trackColourId).withMultipliedAlpha (alpha));
    g.strokePath (value, stroke);

    const auto radius = (float) juce::jmin (getSliderThumbRadius (slider), 9);
    const auto knob = juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (thumb);
    // Soft shadow, white (light) or pale grey (dark) knob, and a rim that
    // separates it from a white panel.
    g.setColour (juce::Colours::black.withAlpha ((currentPalette.isDark ? 0.45f : 0.18f) * alpha));
    g.fillEllipse (knob.translated (0.0f, 0.8f).expanded (0.8f));
    g.setColour (slider.findColour (juce::Slider::thumbColourId).withMultipliedAlpha (alpha));
    g.fillEllipse (knob);
    g.setColour (juce::Colours::black.withAlpha ((currentPalette.isDark ? 0.35f : 0.28f) * alpha));
    g.drawEllipse (knob.reduced (0.5f), 1.0f);
}

void GcLookAndFeel::drawMenuBarBackground (juce::Graphics& g, int width, int height, bool, juce::MenuBarComponent&)
{
    g.fillAll (findColour (sidebarBackgroundColourId));
    g.setColour (findColour (separatorColourId));
    g.fillRect (0, height - 1, width, 1);
}
} // namespace gc::gui
