#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/* Small controls of the guitar window, drawn with the app's theme colours. */
namespace gc::gui
{
/** A labelled on/off switch (SwiftUI Toggle with .switch style): the text on
    the left, the switch at the right edge of the text. */
class SwitchButton final : public juce::ToggleButton
{
public:
    explicit SwitchButton (bool small = false);
    void paintButton (juce::Graphics&, bool isMouseOver, bool isButtonDown) override;
    /** Width that fits the text and the switch. */
    int idealWidth() const;

private:
    juce::Font font() const;
    bool isSmall;
};

/** Input level bar with a "Level" / "Clipping" caption (Swift LevelMeter). */
class LevelMeter final : public juce::Component
{
public:
    LevelMeter();
    void setLevel (float peak, bool clipping);
    float peak() const { return level; }
    bool isClipping() const { return clips; }
    /** The caption shown: "Level" or "Clipping" (translated). */
    juce::String caption() const;
    void paint (juce::Graphics&) override;
    /** A progress bar named by the caption, valued in percent. */
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    float level = 0;
    bool clips = false;
};

/** Needle from −50 to +50 cents (Swift CentsGauge). */
class CentsGauge final : public juce::Component
{
public:
    void setCents (double cents);
    double cents() const { return value; }
    /** The needle's x position inside the component. */
    float needleX() const;
    void paint (juce::Graphics&) override;
    /** "Tuner", valued "+3 cents" (Swift: the gauge's accessibility label). */
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    double value = 0;
};

/** A disclosure header (SwiftUI DisclosureGroup): chevron + title; clicking toggles. */
class DisclosureButton final : public juce::Button
{
public:
    /** @param fontHeight bold above 15 points (section titles). */
    explicit DisclosureButton (float fontHeight = 13.0f);
    void paintButton (juce::Graphics&, bool isMouseOver, bool isButtonDown) override;

private:
    float height;
};

/** A rounded card behind a group of controls (accent tint or panel colour). */
void paintCard (juce::Graphics& g, const juce::Component& owner, juce::Rectangle<int> area, bool accentTint);
} // namespace gc::gui
