#pragma once

#include "gc/gui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <optional>

/* Small building blocks shared by the practice view, the mixer and the
   transport bar: SF Symbol stand-ins drawn as paths, an icon button and the
   fixed signal colours the Swift views used (.orange, .yellow, .red). */
namespace gc::gui::practice
{
/** Glyphs fitted into `area`, ready to fill. */
namespace glyphs
{
    juce::Path play (juce::Rectangle<float> area);
    juce::Path pause (juce::Rectangle<float> area);
    juce::Path stop (juce::Rectangle<float> area);
    /** "record.circle": a ring with a dot; `filled` for the recording state. */
    juce::Path record (juce::Rectangle<float> area, bool filled);
    juce::Path bookmark (juce::Rectangle<float> area);
    juce::Path clear (juce::Rectangle<float> area);
    juce::Path repeat (juce::Rectangle<float> area);
    juce::Path pencil (juce::Rectangle<float> area);
    juce::Path trash (juce::Rectangle<float> area);
    juce::Path chevron (juce::Rectangle<float> area, bool down);
    juce::Path checkmark (juce::Rectangle<float> area);
    juce::Path speaker (juce::Rectangle<float> area);
    juce::Path metronome (juce::Rectangle<float> area);
    juce::Path sliders (juce::Rectangle<float> area);
    juce::Path note (juce::Rectangle<float> area);
    juce::Path microphone (juce::Rectangle<float> area);
    juce::Path dial (juce::Rectangle<float> area);
} // namespace glyphs

/** System colours of the Swift views that do not change with the theme. */
juce::Colour orange();
juce::Colour yellow();
juce::Colour red();

/** A glyph (and optional text) button. `bordered` paints the SwiftUI
    `.bordered` background through the LookAndFeel; otherwise it is borderless.
    Not toggled by clicks: owners set the toggle state from the model. */
class IconButton : public juce::Button
{
public:
    using Glyph = std::function<juce::Path (juce::Rectangle<float>)>;

    IconButton (const juce::String& componentID, Glyph glyph);

    void setGlyph (Glyph glyph);
    /** The text after the glyph (the button text). */
    void setText (const juce::String& text) { setButtonText (text); }
    juce::String text() const { return getButtonText(); }
    void setBordered (bool bordered);
    /** Theme colour of the glyph (default: primary text). */
    void setTint (ThemeColourIds colourId);
    /** A fixed glyph colour (overrides the theme tint). */
    void setFixedTint (std::optional<juce::Colour> colour);
    void setGlyphSize (float size);
    /** Draw the glyph after the text (a menu's chevron). */
    void setGlyphTrailing (bool trailing);
    void setFont (juce::Font font);
    /** Width that fits the glyph and the text. */
    int idealWidth() const;
    /** Also names a glyph-only button for screen readers (SwiftUI reads an
        icon button's help), unless the owner gave it a title of its own. */
    void setTooltip (const juce::String& newTooltip) override;

    void paintButton (juce::Graphics&, bool isMouseOverButton, bool isButtonDown) override;

private:
    Glyph glyph;
    bool isBordered = false;
    ThemeColourIds tint = primaryTextColourId;
    std::optional<juce::Colour> fixedTint;
    float glyphSize = 14.0f;
    bool glyphTrailing = false;
    juce::Font font { juce::FontOptions (13.0f) };
};

/** Text width in whole points. */
int textWidth (const juce::Font& font, const juce::String& text);
} // namespace gc::gui::practice
