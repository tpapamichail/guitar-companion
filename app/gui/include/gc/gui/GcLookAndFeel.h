#pragma once

#include "gc/gui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::gui
{
/** LookAndFeel close to the Swift app: rounded controls, teal accent,
    grouped panels, light and dark palettes. */
class GcLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    GcLookAndFeel();

    /** Sets every JUCE and app colour id from the palette. */
    void setPalette (const Palette& palette);
    const Palette& palette() const { return currentPalette; }

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
                               bool isMouseOverButton, bool isButtonDown) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool isMouseOverButton, bool isButtonDown) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown, int buttonX, int buttonY,
                       int buttonW, int buttonH, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
    /** Linear sliders: a thin rounded track, the value part in the accent and a
        knob with a rim and soft shadow (visible on white panels, like macOS). */
    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos, float minSliderPos,
                           float maxSliderPos, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawMenuBarBackground (juce::Graphics&, int width, int height, bool isMouseOverBar,
                                juce::MenuBarComponent&) override;

private:
    Palette currentPalette;
};
} // namespace gc::gui
