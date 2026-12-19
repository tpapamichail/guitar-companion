#pragma once

#include "gc/gui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::gui
{
/** LookAndFeel close to the Swift app on macOS 27: the system UI font
    (Typography), bordered push and pop-up buttons with the tinted chevron
    badge, switches and checkboxes, thin sliders with a white knob, overlay
    scrollbars, rounded menus with an accent-blue highlight, the teal tint for
    prominent buttons and segmented selections. Light and dark palettes. */
class GcLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    GcLookAndFeel();

    /** Sets every JUCE and app colour id from the palette. */
    void setPalette (const Palette& palette);
    const Palette& palette() const { return currentPalette; }

    /** Corner radius of a bordered control of `height` (macOS 27 push buttons). */
    static float controlCorner (float height);

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
                               bool isMouseOverButton, bool isButtonDown) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool isMouseOverButton, bool isButtonDown) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool isMouseOverButton, bool isButtonDown) override;
    void changeToggleButtonWidthToFitText (juce::ToggleButton&) override;
    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown, int buttonX, int buttonY,
                       int buttonW, int buttonH, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                            bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                            const juce::String& shortcutKeyText, const juce::Drawable* icon,
                            const juce::Colour* textColour) override;
    void drawPopupMenuSectionHeader (juce::Graphics&, const juce::Rectangle<int>& area, const juce::String& sectionName) override;
    void getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int standardMenuItemHeight,
                                    int& idealWidth, int& idealHeight) override;
    int getPopupMenuBorderSize() override { return 5; }
    /** Linear sliders: a thin rounded track, the value part in the accent and a
        white knob with a rim and soft shadow (visible on white panels, like macOS). */
    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos, float minSliderPos,
                           float maxSliderPos, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawMenuBarBackground (juce::Graphics&, int width, int height, bool isMouseOverBar,
                                juce::MenuBarComponent&) override;
    /** Overlay-style scrollbars: a thin rounded thumb and no track. */
    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int width, int height, bool isScrollbarVertical,
                        int thumbStartPosition, int thumbSize, bool isMouseOver, bool isMouseDown) override;
    int getDefaultScrollbarWidth() override { return 10; }
    bool areScrollbarButtonsVisible() override { return false; }
    void fillTextEditorBackground (juce::Graphics&, int width, int height, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int width, int height, juce::TextEditor&) override;
    juce::Font getAlertWindowTitleFont() override;
    juce::Font getAlertWindowMessageFont() override;
    juce::Font getAlertWindowFont() override;
    juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos,
                                           juce::Rectangle<int> parentArea) override;
    void drawTooltip (juce::Graphics&, const juce::String& text, int width, int height) override;
    /** macOS linear ProgressView: a capsule track with the tint fill (circular bars keep JUCE's look). */
    void drawProgressBar (juce::Graphics&, juce::ProgressBar&, int width, int height, double progress,
                          const juce::String& textToShow) override;
    bool isProgressBarOpaque (juce::ProgressBar&) override { return false; }

private:
    Palette currentPalette;
};
} // namespace gc::gui
