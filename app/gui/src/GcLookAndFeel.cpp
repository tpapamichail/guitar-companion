#include "gc/gui/GcLookAndFeel.h"

#include "gc/gui/Typography.h"

namespace gc::gui
{
namespace
{
    juce::String styleOf (const juce::Component& component)
    {
        return component.getProperties()[Theme::styleProperty].toString();
    }

    /** macOS chevron(s): one pointing down (pull-down) or up-and-down (pop-up). */
    juce::Path chevrons (juce::Rectangle<float> r, bool upAndDown)
    {
        juce::Path p;
        const auto cx = r.getCentreX(), cy = r.getCentreY();
        const auto w = r.getWidth() * 0.26f, h = r.getHeight() * 0.16f;
        if (upAndDown)
        {
            p.startNewSubPath (cx - w, cy - h * 0.6f);
            p.lineTo (cx, cy - h * 0.6f - h * 1.4f);
            p.lineTo (cx + w, cy - h * 0.6f);
            p.startNewSubPath (cx - w, cy + h * 0.6f);
            p.lineTo (cx, cy + h * 0.6f + h * 1.4f);
            p.lineTo (cx + w, cy + h * 0.6f);
        }
        else
        {
            p.startNewSubPath (cx - w, cy - h * 0.7f);
            p.lineTo (cx, cy + h * 0.9f);
            p.lineTo (cx + w, cy - h * 0.7f);
        }
        return p;
    }
} // namespace

GcLookAndFeel::GcLookAndFeel()
{
    // Every font made without a family name (FontOptions (size)) resolves to the
    // OS UI typeface instead of JUCE's Lucida Grande / Verdana defaults.
    setDefaultSansSerifTypefaceName (Typography::uiFamily());
    setPalette (Palette::light());
}

float GcLookAndFeel::controlCorner (float height)
{
    if (height < 20.0f)
        return 5.0f;
    return height < 26.0f ? 6.0f : 7.0f;
}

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
        { juce::ComboBox::outlineColourId, p.controlBorder },
        { juce::ComboBox::arrowColourId, p.onAccent },
        { juce::ComboBox::focusedOutlineColourId, p.selection },
        { juce::PopupMenu::backgroundColourId, p.isDark ? juce::Colour (0xff2c2c2e) : juce::Colour (0xfff6f6f6) },
        { juce::PopupMenu::textColourId, p.text },
        { juce::PopupMenu::headerTextColourId, p.secondaryText },
        { juce::PopupMenu::highlightedBackgroundColourId, p.selection },
        { juce::PopupMenu::highlightedTextColourId, juce::Colours::white },
        { juce::TextEditor::backgroundColourId, p.isDark ? juce::Colour (0xff2a2a2a) : juce::Colours::white },
        { juce::TextEditor::textColourId, p.text },
        { juce::TextEditor::outlineColourId, p.controlBorder },
        { juce::TextEditor::focusedOutlineColourId, p.selection.withAlpha (0.6f) },
        { juce::TextEditor::highlightColourId, p.isDark ? juce::Colour (0xff3f638b) : juce::Colour (0xffb3d7ff) },
        { juce::TextEditor::highlightedTextColourId, p.text },
        { juce::CaretComponent::caretColourId, p.text },
        { juce::ListBox::backgroundColourId, juce::Colours::transparentBlack },
        { juce::ListBox::textColourId, p.text },
        { juce::ListBox::outlineColourId, p.separator },
        { juce::ScrollBar::thumbColourId, p.isDark ? juce::Colours::white.withAlpha (0.35f) : juce::Colours::black.withAlpha (0.3f) },
        { juce::ScrollBar::trackColourId, juce::Colours::transparentBlack },
        { juce::Slider::backgroundColourId, p.control },
        { juce::Slider::trackColourId, p.accent },
        { juce::Slider::thumbColourId, p.isDark ? juce::Colour (0xffd8d8dc) : juce::Colours::white },
        { juce::Slider::textBoxTextColourId, p.text },
        { juce::Slider::textBoxBackgroundColourId, p.panel },
        { juce::Slider::textBoxOutlineColourId, p.separator },
        { juce::AlertWindow::backgroundColourId, p.isDark ? juce::Colour (0xff2c2c2e) : juce::Colour (0xfff6f6f6) },
        { juce::AlertWindow::textColourId, p.text },
        { juce::AlertWindow::outlineColourId, p.separator },
        { juce::TooltipWindow::backgroundColourId, p.isDark ? juce::Colour (0xff2c2c2e) : juce::Colour (0xfff6f6f6) },
        { juce::TooltipWindow::textColourId, p.text },
        { juce::TooltipWindow::outlineColourId, p.separator },
        { juce::GroupComponent::outlineColourId, p.separator },
        { juce::GroupComponent::textColourId, p.secondaryText },
    };
    for (const auto& [id, colour] : colours)
        setColour (id, colour);
}

// MARK: Buttons

void GcLookAndFeel::drawButtonBackground (juce::Graphics& g,
                                          juce::Button& button,
                                          const juce::Colour& backgroundColour,
                                          bool isMouseOverButton,
                                          bool isButtonDown)
{
    const auto style = styleOf (button);
    const auto bounds = button.getLocalBounds().toFloat();
    const auto enabledAlpha = button.isEnabled() ? 1.0f : 0.5f;

    if (style == Theme::sidebarStyle || style == Theme::toolbarStyle)
    {
        // Borderless: the selected sidebar row gets the neutral sidebar
        // selection, toolbar items a soft highlight while hovered or pressed.
        if (button.getToggleState() && style == Theme::sidebarStyle)
            g.setColour (findColour (sidebarSelectionColourId));
        else if (isButtonDown)
            g.setColour (findColour (primaryTextColourId).withAlpha (0.14f));
        else if (isMouseOverButton)
            g.setColour (findColour (primaryTextColourId).withAlpha (0.07f));
        else
            return;
        g.fillRoundedRectangle (bounds.reduced (style == Theme::sidebarStyle ? 2.0f : 0.0f, 1.0f), 6.0f);
        return;
    }
    if (style == Theme::linkStyle)
        return;

    const auto corner = controlCorner (bounds.getHeight());
    const auto prominent = style == Theme::prominentStyle || button.getToggleState();
    auto shapeBounds = bounds.reduced (0.5f, 0.5f);
    if (! prominent && ! currentPalette.isDark)
        shapeBounds = shapeBounds.withTrimmedBottom (0.5f); // room for the shadow

    // Segmented controls join their neighbours with square inner corners.
    const auto left = ! button.isConnectedOnLeft();
    const auto right = ! button.isConnectedOnRight();
    juce::Path shape;
    shape.addRoundedRectangle (shapeBounds.getX(), shapeBounds.getY(), shapeBounds.getWidth(), shapeBounds.getHeight(),
                               corner, corner, left, right, left, right);

    auto fill = prominent ? findColour (accentColourId) : backgroundColour;
    if (isButtonDown)
        fill = prominent ? fill.darker (0.18f) : (currentPalette.isDark ? fill.brighter (0.25f) : fill.darker (0.1f));
    else if (isMouseOverButton && ! prominent)
        fill = currentPalette.isDark ? fill.brighter (0.08f) : fill.darker (0.02f);
    fill = fill.withMultipliedAlpha (enabledAlpha);

    if (! currentPalette.isDark && ! prominent)
    {
        // The light push button's soft drop shadow.
        g.setColour (juce::Colours::black.withAlpha (0.10f * enabledAlpha));
        g.fillPath (shape, juce::AffineTransform::translation (0.0f, 0.6f));
    }
    g.setColour (fill);
    g.fillPath (shape);
    if (! prominent)
    {
        g.setColour (findColour (controlBorderColourId).withMultipliedAlpha (enabledAlpha));
        g.strokePath (shape, juce::PathStrokeType (currentPalette.isDark ? 0.5f : 0.75f));
    }
    else if (button.isConnectedOnLeft() || button.isConnectedOnRight())
    {
        g.setColour (findColour (controlBorderColourId));
        g.strokePath (shape, juce::PathStrokeType (0.5f));
    }
}

void GcLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool isMouseOver, bool isDown)
{
    const auto style = styleOf (button);
    g.setFont (getTextButtonFont (button, button.getHeight()));

    juce::Colour colour;
    if (style == Theme::prominentStyle)
        colour = findColour (onAccentTextColourId);
    else if (style == Theme::sidebarStyle || style == Theme::toolbarStyle)
        colour = findColour (primaryTextColourId);
    else if (style == Theme::linkStyle)
        colour = findColour (linkColourId).withMultipliedAlpha (isDown ? 0.7f : (isMouseOver ? 0.85f : 1.0f));
    else
        colour = button.findColour (button.getToggleState() ? juce::TextButton::textColourOnId
                                                            : juce::TextButton::textColourOffId);
    g.setColour (colour.withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.45f));

    if (style == Theme::sidebarStyle || style == Theme::linkStyle)
    {
        g.drawFittedText (button.getButtonText(), button.getLocalBounds().reduced (style == Theme::linkStyle ? 0 : 12, 0),
                          style == Theme::linkStyle ? juce::Justification::centredLeft : juce::Justification::centredLeft, 1);
        return;
    }
    g.drawFittedText (button.getButtonText(), button.getLocalBounds().reduced (8, 1), juce::Justification::centred, 2, 0.9f);
}

juce::Font GcLookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    // Push buttons use the body style; small controls the callout size.
    return buttonHeight < 20 ? Typography::font (TextStyle::subheadline) : Typography::font (TextStyle::body);
}

void GcLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool isMouseOver, bool isDown)
{
    const auto on = button.getToggleState();
    const auto alpha = button.isEnabled() ? 1.0f : 0.45f;
    const auto bounds = button.getLocalBounds().toFloat();
    const auto font = Typography::font (TextStyle::body);
    juce::Rectangle<float> indicator;

    if (styleOf (button) == Theme::switchStyle)
    {
        // macOS switch: a capsule track and a white knob with a soft shadow.
        const auto height = juce::jmin (18.0f, bounds.getHeight() - 2.0f);
        const auto width = height * 1.72f;
        const auto track = juce::Rectangle<float> (bounds.getRight() - width - 1.0f, bounds.getCentreY() - height * 0.5f, width, height);
        auto off = currentPalette.isDark ? juce::Colours::white.withAlpha (0.16f) : juce::Colours::black.withAlpha (0.09f);
        if (isDown)
            off = off.withMultipliedAlpha (1.5f);
        g.setColour ((on ? findColour (accentColourId) : off).withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (track, height * 0.5f);
        if (! on)
        {
            g.setColour (findColour (controlBorderColourId).withMultipliedAlpha (alpha));
            g.drawRoundedRectangle (track.reduced (0.25f), height * 0.5f, 0.5f);
        }
        const auto knobSize = height - 2.0f;
        const auto knob = juce::Rectangle<float> (knobSize, knobSize)
                              .withCentre ({ on ? track.getRight() - height * 0.5f : track.getX() + height * 0.5f, track.getCentreY() });
        g.setColour (juce::Colours::black.withAlpha (0.22f * alpha));
        g.fillEllipse (knob.translated (0.0f, 0.6f).expanded (0.4f));
        g.setColour (juce::Colours::white.withMultipliedAlpha (alpha));
        g.fillEllipse (knob);
        // Swift places the switch after the label (trailing).
        g.setColour (button.findColour (juce::ToggleButton::textColourId).withMultipliedAlpha (alpha));
        g.setFont (font);
        g.drawFittedText (button.getButtonText(), button.getLocalBounds().withTrimmedRight ((int) width + 8),
                          juce::Justification::centredLeft, 1, 0.9f);
        return;
    }

    // macOS checkbox: a 14 pt rounded square, tinted with a white check when on.
    indicator = juce::Rectangle<float> (14.0f, 14.0f).withCentre ({ 8.0f, bounds.getCentreY() });
    if (on)
    {
        g.setColour (findColour (accentColourId).withMultipliedAlpha (alpha * (isDown ? 0.8f : 1.0f)));
        g.fillRoundedRectangle (indicator, 3.5f);
        juce::Path tick;
        tick.startNewSubPath (indicator.getX() + 3.5f, indicator.getCentreY() + 0.2f);
        tick.lineTo (indicator.getX() + 6.0f, indicator.getBottom() - 3.8f);
        tick.lineTo (indicator.getRight() - 3.2f, indicator.getY() + 3.6f);
        g.setColour (juce::Colours::white.withMultipliedAlpha (alpha));
        g.strokePath (tick, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    else
    {
        if (! currentPalette.isDark)
        {
            g.setColour (juce::Colours::black.withAlpha (0.08f * alpha));
            g.fillRoundedRectangle (indicator.translated (0.0f, 0.5f), 3.5f);
        }
        g.setColour ((currentPalette.isDark ? juce::Colours::white.withAlpha (isMouseOver ? 0.2f : 0.14f)
                                            : juce::Colours::white).withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (indicator, 3.5f);
        g.setColour (findColour (controlBorderColourId).withMultipliedAlpha (alpha * 1.4f));
        g.drawRoundedRectangle (indicator.reduced (0.25f), 3.5f, 0.75f);
    }
    g.setColour (button.findColour (juce::ToggleButton::textColourId).withMultipliedAlpha (alpha));
    g.setFont (font);
    g.drawFittedText (button.getButtonText(), button.getLocalBounds().withTrimmedLeft ((int) indicator.getRight() + 6),
                      juce::Justification::centredLeft, 10);
}

void GcLookAndFeel::changeToggleButtonWidthToFitText (juce::ToggleButton& button)
{
    const auto text = juce::GlyphArrangement::getStringWidthInt (Typography::font (TextStyle::body), button.getButtonText());
    const auto indicator = styleOf (button) == Theme::switchStyle ? 40 : 22;
    button.setSize (text + indicator + 4, button.getHeight());
}

// MARK: Pop-up buttons

void GcLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown, int, int, int, int,
                                  juce::ComboBox& box)
{
    const auto alpha = box.isEnabled() ? 1.0f : 0.5f;
    const auto bounds = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height);
    const auto corner = controlCorner ((float) height);
    auto shape = bounds.reduced (0.5f);
    if (! currentPalette.isDark)
    {
        shape = shape.withTrimmedBottom (0.5f);
        g.setColour (juce::Colours::black.withAlpha (0.10f * alpha));
        g.fillRoundedRectangle (shape.translated (0.0f, 0.6f), corner);
    }
    auto fill = box.findColour (juce::ComboBox::backgroundColourId);
    if (isButtonDown)
        fill = currentPalette.isDark ? fill.brighter (0.25f) : fill.darker (0.1f);
    g.setColour (fill.withMultipliedAlpha (alpha));
    g.fillRoundedRectangle (shape, corner);
    g.setColour (box.findColour (box.hasKeyboardFocus (true) ? juce::ComboBox::focusedOutlineColourId
                                                             : juce::ComboBox::outlineColourId)
                     .withMultipliedAlpha (alpha));
    g.drawRoundedRectangle (shape, corner, currentPalette.isDark ? 0.5f : 0.75f);

    // The tinted badge with the pop-up's up/down chevrons.
    const auto badgeSize = juce::jmin ((float) height - 6.0f, 16.0f);
    const auto badge = juce::Rectangle<float> (badgeSize, badgeSize)
                           .withCentre ({ (float) width - 3.0f - badgeSize * 0.5f, bounds.getCentreY() });
    g.setColour (findColour (accentColourId).withMultipliedAlpha (alpha));
    g.fillRoundedRectangle (badge, juce::jmin (4.0f, badgeSize * 0.28f));
    g.setColour (box.findColour (juce::ComboBox::arrowColourId).withMultipliedAlpha (alpha));
    g.strokePath (chevrons (badge, true),
                  juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::Font GcLookAndFeel::getComboBoxFont (juce::ComboBox& box)
{
    return box.getHeight() < 20 ? Typography::font (TextStyle::subheadline) : Typography::font (TextStyle::body);
}

void GcLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    const auto badge = juce::jmin (box.getHeight() - 6, 16) + 6;
    label.setBounds (1, 1, box.getWidth() - badge - 2, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
    label.setBorderSize ({ 0, 8, 0, 2 });
}

// MARK: Menus

juce::Font GcLookAndFeel::getPopupMenuFont() { return Typography::font (TextStyle::body); }

void GcLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    const auto bounds = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height);
    g.fillAll (findColour (juce::PopupMenu::backgroundColourId));
    g.setColour (findColour (separatorColourId));
    g.drawRect (bounds, 0.5f);
}

void GcLookAndFeel::getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int standardMenuItemHeight,
                                               int& idealWidth, int& idealHeight)
{
    if (isSeparator)
    {
        idealWidth = 50;
        idealHeight = 11;
        return;
    }
    const auto font = getPopupMenuFont();
    idealHeight = standardMenuItemHeight > 0 ? standardMenuItemHeight : 22;
    idealWidth = juce::GlyphArrangement::getStringWidthInt (font, text) + 46;
}

void GcLookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator,
                                       bool isActive, bool isHighlighted, bool isTicked, bool hasSubMenu,
                                       const juce::String& text, const juce::String& shortcutKeyText,
                                       const juce::Drawable* icon, const juce::Colour* textColour)
{
    if (isSeparator)
    {
        g.setColour (findColour (separatorColourId));
        g.fillRect (area.reduced (10, 0).withSizeKeepingCentre (area.getWidth() - 20, 1));
        return;
    }
    auto r = area.toFloat();
    auto colour = textColour != nullptr ? *textColour : findColour (juce::PopupMenu::textColourId);
    if (isHighlighted && isActive)
    {
        g.setColour (findColour (juce::PopupMenu::highlightedBackgroundColourId));
        g.fillRoundedRectangle (r.reduced (5.0f, 0.0f), 4.0f);
        colour = findColour (juce::PopupMenu::highlightedTextColourId);
    }
    if (! isActive)
        colour = findColour (tertiaryTextColourId);
    g.setColour (colour);
    g.setFont (getPopupMenuFont());

    auto content = area.reduced (5, 0).withTrimmedLeft (4);
    auto tickArea = content.removeFromLeft (18);
    if (isTicked)
    {
        juce::Path tick;
        const auto t = tickArea.toFloat().withSizeKeepingCentre (10.0f, 10.0f);
        tick.startNewSubPath (t.getX(), t.getCentreY());
        tick.lineTo (t.getX() + 3.5f, t.getBottom() - 1.0f);
        tick.lineTo (t.getRight(), t.getY() + 0.5f);
        g.strokePath (tick, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    else if (icon != nullptr)
    {
        icon->drawWithin (g, tickArea.toFloat().reduced (2.0f), juce::RectanglePlacement::centred, 1.0f);
    }
    if (hasSubMenu)
    {
        const auto arrow = content.removeFromRight (14).toFloat().withSizeKeepingCentre (8.0f, 10.0f);
        juce::Path p;
        p.startNewSubPath (arrow.getX() + 2.0f, arrow.getY());
        p.lineTo (arrow.getRight() - 1.0f, arrow.getCentreY());
        p.lineTo (arrow.getX() + 2.0f, arrow.getBottom());
        g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    if (shortcutKeyText.isNotEmpty())
    {
        g.setColour (isHighlighted ? colour : findColour (secondaryTextColourId));
        g.drawText (shortcutKeyText, content.withTrimmedRight (6), juce::Justification::centredRight, true);
        g.setColour (colour);
    }
    g.drawFittedText (text, content.withTrimmedRight (8), juce::Justification::centredLeft, 1);
}

void GcLookAndFeel::drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area,
                                                const juce::String& sectionName)
{
    g.setFont (Typography::font (TextStyle::subheadline, FontWeight::semibold));
    g.setColour (findColour (juce::PopupMenu::headerTextColourId));
    g.drawFittedText (sectionName, area.withTrimmedLeft (14).withTrimmedRight (6), juce::Justification::bottomLeft, 1);
}

// MARK: Sliders, scrollbars, text fields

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
    g.setColour (currentPalette.isDark ? juce::Colours::white.withAlpha (0.18f * alpha)
                                       : juce::Colours::black.withAlpha (0.09f * alpha));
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
    g.fillAll (findColour (toolbarBackgroundColourId));
    g.setColour (findColour (separatorColourId));
    g.fillRect (0, height - 1, width, 1);
}

void GcLookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar& bar, int x, int y, int width, int height,
                                   bool vertical, int thumbStart, int thumbSize, bool isMouseOver, bool isMouseDown)
{
    if (thumbSize <= 0)
        return;
    const auto thickness = (isMouseOver || isMouseDown) ? 7.0f : 5.0f;
    juce::Rectangle<float> thumb;
    if (vertical)
        thumb = { (float) (x + width) - thickness - 2.0f, (float) thumbStart + 1.0f, thickness, (float) thumbSize - 2.0f };
    else
        thumb = { (float) thumbStart + 1.0f, (float) (y + height) - thickness - 2.0f, (float) thumbSize - 2.0f, thickness };
    g.setColour (bar.findColour (juce::ScrollBar::thumbColourId).withMultipliedAlpha (isMouseDown ? 1.3f : 1.0f));
    g.fillRoundedRectangle (thumb, thickness * 0.5f);
}

void GcLookAndFeel::fillTextEditorBackground (juce::Graphics& g, int width, int height, juce::TextEditor& editor)
{
    g.setColour (editor.findColour (juce::TextEditor::backgroundColourId));
    g.fillRoundedRectangle (juce::Rectangle<float> ((float) width, (float) height).reduced (0.5f), 5.0f);
}

void GcLookAndFeel::drawTextEditorOutline (juce::Graphics& g, int width, int height, juce::TextEditor& editor)
{
    if (! editor.isEnabled())
        return;
    const auto bounds = juce::Rectangle<float> ((float) width, (float) height).reduced (0.5f);
    if (editor.hasKeyboardFocus (true) && ! editor.isReadOnly())
    {
        g.setColour (editor.findColour (juce::TextEditor::focusedOutlineColourId));
        g.drawRoundedRectangle (bounds.reduced (1.0f), 5.0f, 2.5f);
    }
    else
    {
        g.setColour (editor.findColour (juce::TextEditor::outlineColourId));
        g.drawRoundedRectangle (bounds, 5.0f, 0.75f);
    }
}

// MARK: Alerts and tooltips

juce::Font GcLookAndFeel::getAlertWindowTitleFont() { return Typography::font (TextStyle::headline); }
juce::Font GcLookAndFeel::getAlertWindowMessageFont() { return Typography::font (TextStyle::subheadline); }
juce::Font GcLookAndFeel::getAlertWindowFont() { return Typography::font (TextStyle::body); }

juce::Rectangle<int> GcLookAndFeel::getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos,
                                                      juce::Rectangle<int> parentArea)
{
    const auto font = Typography::font (TextStyle::subheadline);
    const auto w = juce::jmin (320, juce::GlyphArrangement::getStringWidthInt (font, tipText) + 16);
    const auto h = 22;
    return juce::Rectangle<int> (screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 24,
                                 screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 6) : screenPos.y + 6, w, h)
        .constrainedWithin (parentArea);
}

void GcLookAndFeel::drawProgressBar (juce::Graphics& g, juce::ProgressBar& bar, int width, int height, double progress,
                                     const juce::String& textToShow)
{
    if (bar.getResolvedStyle() != juce::ProgressBar::Style::linear)
    {
        LookAndFeel_V4::drawProgressBar (g, bar, width, height, progress, textToShow);
        return;
    }
    const auto alpha = bar.isEnabled() ? 1.0f : 0.5f;
    const auto track = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height)
                           .withSizeKeepingCentre ((float) width, juce::jmin ((float) height, 6.0f));
    const auto radius = track.getHeight() * 0.5f;
    g.setColour ((currentPalette.isDark ? juce::Colours::white.withAlpha (0.1f) : juce::Colours::black.withAlpha (0.05f))
                     .withMultipliedAlpha (alpha));
    g.fillRoundedRectangle (track, radius);
    g.setColour (findColour (accentColourId).withMultipliedAlpha (alpha));
    if (progress >= 0.0 && progress <= 1.0)
    {
        g.fillRoundedRectangle (track.withWidth (juce::jmax (track.getHeight(), track.getWidth() * (float) progress)), radius);
        return;
    }
    // Indeterminate: a short segment sweeping across the track.
    const auto phase = (float) std::fmod (juce::Time::getMillisecondCounterHiRes() / 1400.0, 1.0);
    const auto segment = track.getWidth() * 0.25f;
    auto sweep = track.withWidth (segment).withX (track.getX() - segment + phase * (track.getWidth() + segment));
    g.reduceClipRegion (track.toNearestInt());
    g.fillRoundedRectangle (sweep, radius);
}

void GcLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height)
{
    const auto bounds = juce::Rectangle<float> ((float) width, (float) height);
    g.setColour (findColour (juce::TooltipWindow::backgroundColourId));
    g.fillRoundedRectangle (bounds, 5.0f);
    g.setColour (findColour (juce::TooltipWindow::outlineColourId));
    g.drawRoundedRectangle (bounds.reduced (0.5f), 5.0f, 0.5f);
    g.setColour (findColour (juce::TooltipWindow::textColourId));
    g.setFont (Typography::font (TextStyle::subheadline));
    g.drawFittedText (text, juce::Rectangle<int> (width, height).reduced (8, 2), juce::Justification::centredLeft, 2);
}
} // namespace gc::gui
